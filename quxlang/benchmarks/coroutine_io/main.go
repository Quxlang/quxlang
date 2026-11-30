// The executable measures one I/O sample and reports its worker count and elapsed nanoseconds.
package main

import (
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"runtime"
	"strconv"
	"sync"
	"time"
)

const pageSize = 4096

func measureFile(path string, concurrency, iterations int, writing bool) time.Duration {
	flags := os.O_RDONLY
	if writing {
		flags = os.O_RDWR
	}
	file, err := os.OpenFile(path, flags, 0)
	if err != nil {
		log.Fatal(err)
	}
	defer file.Close()

	var ready, done sync.WaitGroup
	ready.Add(concurrency)
	done.Add(concurrency)
	startSignal := make(chan struct{})
	for index := 0; index < concurrency; index++ {
		go func(index int) {
			defer done.Done()
			var page [pageSize]byte
			marker := byte(1 + index%251)
			offset := int64(index) * pageSize
			ready.Done()
			<-startSignal
			if writing {
				page[0], page[pageSize-1] = marker, marker
				for iteration := 0; iteration < iterations; iteration++ {
					count, err := file.WriteAt(page[:], offset)
					if err != nil || count != pageSize {
						log.Fatalf("positioned write at %d: %d bytes, %v", offset, count, err)
					}
				}
			} else {
				for iteration := 0; iteration < iterations; iteration++ {
					count, err := file.ReadAt(page[:], offset)
					if err != nil || count != pageSize || page[0] != marker || page[pageSize-1] != marker {
						log.Fatalf("positioned read at %d failed verification: %d bytes, %v", offset, count, err)
					}
				}
			}
		}(index)
	}
	ready.Wait()
	start := time.Now()
	close(startSignal)
	done.Wait()
	return time.Since(start)
}

func echoServer(socket *net.TCPConn, iterations int) {
	var payload [1]byte
	for iteration := 0; iteration < iterations; iteration++ {
		if count, err := socket.Read(payload[:]); err != nil || count != 1 {
			log.Fatalf("TCP server read: %d bytes, %v", count, err)
		}
		if count, err := socket.Write(payload[:]); err != nil || count != 1 {
			log.Fatalf("TCP server write: %d bytes, %v", count, err)
		}
	}
}

func echoClient(socket *net.TCPConn, iterations int) {
	var payload [1]byte
	for iteration := 0; iteration < iterations; iteration++ {
		marker := byte(1 + iteration%251)
		payload[0] = marker
		if count, err := socket.Write(payload[:]); err != nil || count != 1 {
			log.Fatalf("TCP client write: %d bytes, %v", count, err)
		}
		payload[0] = 0
		if count, err := socket.Read(payload[:]); err != nil || count != 1 || payload[0] != marker {
			log.Fatalf("TCP echo failed verification: %d bytes, %v", count, err)
		}
	}
}

func measureTCP(concurrency, iterations int) time.Duration {
	listener, err := net.ListenTCP("tcp4", &net.TCPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		log.Fatal(err)
	}
	defer listener.Close()

	clients := make([]*net.TCPConn, concurrency)
	servers := make([]*net.TCPConn, concurrency)
	for index := 0; index < concurrency; index++ {
		client, err := net.DialTCP("tcp4", nil, listener.Addr().(*net.TCPAddr))
		if err != nil {
			log.Fatal(err)
		}
		server, err := listener.AcceptTCP()
		if err != nil {
			log.Fatal(err)
		}
		clients[index], servers[index] = client, server
	}

	var ready, done sync.WaitGroup
	ready.Add(2 * concurrency)
	done.Add(2 * concurrency)
	startSignal := make(chan struct{})
	for index := 0; index < concurrency; index++ {
		go func(socket *net.TCPConn) {
			defer done.Done()
			ready.Done()
			echoServer(socket, iterations)
		}(servers[index])
		go func(socket *net.TCPConn) {
			defer done.Done()
			ready.Done()
			<-startSignal
			echoClient(socket, iterations)
		}(clients[index])
	}
	ready.Wait()
	start := time.Now()
	close(startSignal)
	done.Wait()
	elapsed := time.Since(start)

	// Close the server first so repeated samples don't accumulate client ports in TIME_WAIT.
	var payload [1]byte
	for index := range clients {
		if err := servers[index].Close(); err != nil {
			log.Fatal(err)
		}
		if count, err := clients[index].Read(payload[:]); count != 0 || err != io.EOF {
			log.Fatalf("TCP client expected EOF: %d bytes, %v", count, err)
		}
		if err := clients[index].Close(); err != nil {
			log.Fatal(err)
		}
	}
	return elapsed
}

func positiveInteger(argument string) int {
	value, err := strconv.Atoi(argument)
	if err != nil || value < 1 {
		log.Fatalf("expected a positive integer, got %q", argument)
	}
	return value
}

func main() {
	if len(os.Args) != 5 {
		log.Fatal("expected workload, concurrency, iterations, and fixture path")
	}
	concurrency := positiveInteger(os.Args[2])
	iterations := positiveInteger(os.Args[3])

	var elapsed time.Duration
	switch os.Args[1] {
	case "file-read":
		elapsed = measureFile(os.Args[4], concurrency, iterations, false)
	case "file-write":
		elapsed = measureFile(os.Args[4], concurrency, iterations, true)
	case "tcp-echo":
		elapsed = measureTCP(concurrency, iterations)
	default:
		log.Fatalf("unknown workload %q", os.Args[1])
	}
	fmt.Println("go", runtime.GOMAXPROCS(0), elapsed.Nanoseconds())
}
