// Command load measures a local HTTP server using persistent, independently verified HTTP/1.1 connections.
package main

import (
	"bufio"
	"bytes"
	"crypto/tls"
	"crypto/x509"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"math/bits"
	"net"
	"os"
	"slices"
	"strconv"
	"sync"
	"time"
)

type exchange struct {
	request []byte
	body    []byte
	media   string
}

type item struct {
	ID       uint64   `json:"id"`
	Name     string   `json:"name"`
	Category string   `json:"category"`
	Price    uint64   `json:"price"`
	Quantity uint64   `json:"quantity"`
	Active   bool     `json:"active"`
	Tags     []string `json:"tags"`
	Rating   struct {
		Score uint64 `json:"score"`
		Count uint64 `json:"count"`
	} `json:"rating"`
	Total uint64 `json:"total"`
}

func workload(profile, path string) []exchange {
	const get = "GET /baseline11?a=13&b=42 HTTP/1.1\r\nHost: localhost\r\n\r\n"
	const post = "POST /baseline11?a=13&b=42 HTTP/1.1\r\nHost: localhost\r\nContent-Type: text/plain\r\n"
	switch profile {
	case "baseline":
		return []exchange{
			{[]byte(get), []byte("55"), "text/plain"},
			{[]byte(post + "Content-Length: 2\r\n\r\n20"), []byte("75"), "text/plain"},
			{[]byte(post + "Transfer-Encoding: chunked\r\n\r\n2\r\n20\r\n0\r\n\r\n"), []byte("75"), "text/plain"},
		}
	case "json", "json-tls":
		input, err := os.ReadFile(path)
		if err != nil {
			log.Fatal(err)
		}
		var data []item
		if err := json.Unmarshal(input, &data); err != nil || len(data) != 50 {
			log.Fatal("expected the 50-item HTTP Arena dataset")
		}
		var result []exchange
		for _, pair := range [][2]int{{1, 3}, {5, 7}, {10, 2}, {15, 5}, {25, 4}, {40, 8}, {50, 6}} {
			count, multiplier := pair[0], pair[1]
			for index := range data[:count] {
				record := &data[index]
				record.Total = record.Price * record.Quantity * uint64(multiplier)
			}
			expected, err := json.Marshal(struct {
				Items []item `json:"items"`
				Count int    `json:"count"`
			}{data[:count], count})
			if err != nil {
				log.Fatal(err)
			}
			request := fmt.Sprintf("GET /json/%d?m=%d HTTP/1.1\r\nHost: localhost\r\n\r\n", count, multiplier)
			result = append(result, exchange{[]byte(request), expected, "application/json"})
		}
		return result
	default:
		log.Fatalf("unknown profile %q", profile)
		return nil
	}
}

type connection struct {
	socket net.Conn
	reader *bufio.Reader
	body   []byte
	start  int
}

func connect(address string, security *tls.Config, maximum int) (*connection, error) {
	socket, err := net.DialTimeout("tcp", address, 15*time.Second)
	if err != nil {
		return nil, err
	}
	if security != nil {
		socket.SetDeadline(time.Now().Add(60 * time.Second))
		encrypted := tls.Client(socket, security)
		if err := encrypted.Handshake(); err != nil {
			socket.Close()
			return nil, err
		}
		if encrypted.ConnectionState().NegotiatedProtocol != "http/1.1" {
			encrypted.Close()
			return nil, fmt.Errorf("unexpected ALPN protocol")
		}
		socket = encrypted
	}
	return &connection{socket: socket, reader: bufio.NewReader(socket), body: make([]byte, maximum)}, nil
}

// Each timed reply must match the independently generated status, length, type and body.
func (c *connection) receive(expected exchange) error {
	line, err := c.reader.ReadSlice('\n')
	if err != nil {
		return err
	}
	if !bytes.HasPrefix(line, []byte("HTTP/1.1 200 ")) {
		return fmt.Errorf("unexpected status %q", line)
	}
	size := -1
	matchedType := false
	for {
		line, err = c.reader.ReadSlice('\n')
		if err != nil {
			return err
		}
		if len(line) == 2 && line[0] == '\r' {
			break
		}
		key, value, found := bytes.Cut(line, []byte(":"))
		if !found {
			return fmt.Errorf("invalid field %q", line)
		}
		if bytes.EqualFold(key, []byte("Content-Length")) {
			size, err = strconv.Atoi(string(bytes.TrimSpace(value)))
			if err != nil {
				return err
			}
		} else if bytes.EqualFold(key, []byte("Content-Type")) {
			matchedType = bytes.Equal(bytes.TrimSpace(value), []byte(expected.media))
		}
	}
	if size != len(expected.body) || !matchedType {
		return fmt.Errorf("unexpected headers, size %d expected %d, media type matched %t", size, len(expected.body), matchedType)
	}
	data := c.body[:size]
	if _, err := io.ReadFull(c.reader, data); err != nil {
		return err
	}
	if !bytes.Equal(data, expected.body) {
		return fmt.Errorf("unexpected body for %q", expected.request)
	}
	return nil
}

// Bins use 16 subdivisions per power of two in microseconds.
type histogram [512]uint64

func (h *histogram) record(elapsed time.Duration) {
	duration := uint64(elapsed.Microseconds()) + 1
	exponent := bits.Len64(duration) - 1
	bin := (exponent-1)*16 + int((duration<<4)>>exponent)
	if bin >= len(h) {
		bin = len(h) - 1
	}
	h[bin]++
}

func (h *histogram) percentile(total uint64, percent uint64) int {
	goal := (total*percent + 99) / 100
	var sum uint64
	for index, count := range h {
		sum += count
		if sum >= goal {
			return ((17 + index%16) << (index / 16)) / 16
		}
	}
	return 0
}

func run(connections []*connection, requests []exchange, batches [][]byte, depth int, duration time.Duration, runNumber int) {
	ready := make(chan struct{})
	type result struct {
		latencies histogram
		finished  time.Time
	}
	results := make([]result, len(connections))
	var finished sync.WaitGroup
	var workers sync.WaitGroup
	var until time.Time
	for index, conn := range connections {
		workers.Add(1)
		finished.Add(1)
		go func(index int, conn *connection) {
			defer finished.Done()
			var latencies histogram
			workers.Done()
			<-ready
			conn.socket.SetDeadline(until.Add(15 * time.Second))
			now := time.Now()
			for now.Before(until) {
				batch := batches[conn.start]
				if n, err := conn.socket.Write(batch); n != len(batch) || err != nil {
					log.Fatalf("connection %d write: %d bytes, %v", index, n, err)
				}
				for position := 0; position < depth; position++ {
					if err := conn.receive(requests[conn.start]); err != nil {
						log.Fatalf("connection %d read: %v", index, err)
					}
					conn.start = (conn.start + 1) % len(requests)
				}
				end := time.Now()
				latencies.record(end.Sub(now))
				now = end
			}
			results[index] = result{latencies: latencies, finished: now}
		}(index, conn)
	}
	workers.Wait()
	start := time.Now()
	until = start.Add(duration)
	close(ready)
	finished.Wait()
	end := start
	var combined histogram
	var count uint64
	perConnection := make([]uint64, len(connections))
	for index := range results {
		if results[index].finished.After(end) {
			end = results[index].finished
		}
		for bin, frequency := range results[index].latencies {
			combined[bin] += frequency
			count += frequency
			perConnection[index] += frequency
		}
	}
	elapsed := end.Sub(start).Seconds()
	if runNumber > 0 {
		total := count * uint64(depth)
		slices.Sort(perConnection)
		fmt.Printf("run=%d requests=%d seconds=%.3f requests/s=%.0f batch_p50_us=%d batch_p99_us=%d batches_per_connection_p10=%d p90=%d\n",
			runNumber, total, elapsed, float64(total)/elapsed, combined.percentile(count, 50), combined.percentile(count, 99),
			perConnection[len(perConnection)/10], perConnection[len(perConnection)*9/10])
	}
}

func main() {
	profile := flag.String("profile", "baseline", "baseline, json, or json-tls")
	address := flag.String("address", "127.0.0.1:8080", "HTTP or HTTPS listener address")
	certificate := flag.String("ca", "server.crt", "PEM trust anchor for json-tls")
	path := flag.String("dataset", "dataset.json", "HTTP Arena JSON dataset")
	count := flag.Int("connections", 4096, "persistent connections")
	depth := flag.Int("pipeline", 1, "requests per batch")
	duration := flag.Duration("duration", 5*time.Second, "duration of each timed run")
	warmup := flag.Duration("warmup", time.Second, "untimed warmup duration")
	runs := flag.Int("runs", 3, "timed runs")
	flag.Parse()
	if *count <= 0 || *depth <= 0 || *runs <= 0 || *duration <= 0 {
		log.Fatal("positive concurrency, pipeline, runs and duration are required")
	}
	requests := workload(*profile, *path)
	batches := make([][]byte, len(requests))
	maximum := 0
	for i, request := range requests {
		maximum = max(maximum, len(request.body))
		for j := 0; j < *depth; j++ {
			batches[i] = append(batches[i], requests[(i+j)%len(requests)].request...)
		}
	}
	var security *tls.Config
	if *profile == "json-tls" {
		pem, err := os.ReadFile(*certificate)
		if err != nil {
			log.Fatal(err)
		}
		roots := x509.NewCertPool()
		if !roots.AppendCertsFromPEM(pem) {
			log.Fatal("invalid trust anchor")
		}
		security = &tls.Config{
			RootCAs: roots, ServerName: "localhost", NextProtos: []string{"http/1.1"}, MinVersion: tls.VersionTLS13,
		}
	}
	start := time.Now()
	connections := make([]*connection, *count)
	slots := make(chan struct{}, 64)
	var opened sync.WaitGroup
	for i := range connections {
		slots <- struct{}{}
		opened.Add(1)
		go func(index int) {
			defer func() { <-slots; opened.Done() }()
			conn, err := connect(*address, security, maximum)
			if err != nil {
				log.Fatalf("connection %d: %v", index, err)
			}
			conn.start = index % len(requests)
			connections[index] = conn
		}(i)
	}
	opened.Wait()
	fmt.Printf("profile=%s connections=%d pipeline=%d connect_seconds=%.3f\n", *profile, *count, *depth, time.Since(start).Seconds())
	if *warmup > 0 {
		run(connections, requests, batches, *depth, *warmup, 0)
	}
	for round := 1; round <= *runs; round++ {
		run(connections, requests, batches, *depth, *duration, round)
	}
	for _, conn := range connections {
		conn.socket.Close()
	}
}
