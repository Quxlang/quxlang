package main

import (
	"fmt"
	"net"
	"strconv"
	"sync"
	"time"
)

// Both parameters vary so that a response on the wrong connection or stream fails validation.
func streamPath(connection, index int) string {
	return fmt.Sprintf("/baseline2?a=%d&b=%d", (connection+1)*1000, index+1)
}

func checkSum(connection, index int, body []byte) {
	expected := (connection+1)*1000 + index + 1
	require(string(body) == strconv.Itoa(expected), "wrong sum on connection %d, request %d", connection, index)
}

func verifyHTTP2Connections(s listeners) {
	const streams = 100
	var sockets [256]net.Conn
	for index := range sockets {
		conn := s.connect(s.h2, "h2")
		send(conn, []byte("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"))
		sendFrame(conn, 4, 0, 0, nil)
		kind, flags, _, _ := readFrame(conn)
		require(kind == 4 && flags == 0, "missing HTTP/2 settings")
		sendFrame(conn, 4, 1, 0, nil)
		sockets[index] = conn
	}
	for index, conn := range sockets {
		check(conn.SetDeadline(time.Now().Add(3 * timeout)))
		var batch []byte
		for request := range streams {
			// GET, https, literal :authority and literal :path.
			headers := join([]byte{0x82, 0x87, 1, 9}, []byte("localhost"), []byte{4}, vector(1, []byte(streamPath(index, request))))
			batch = appendFrame(batch, 1, 5, uint32(2*request+1), headers)
		}
		send(conn, batch)
	}
	for index, conn := range sockets {
		var headers, done [streams]bool
		completed := 0
		for completed < streams {
			kind, flags, id, data := readFrame(conn)
			if kind == 4 || kind == 8 {
				continue
			}
			request := int(id / 2)
			require(id%2 == 1 && request < streams, "unexpected stream %d, frame %d", id, kind)
			if kind == 1 {
				require(!headers[request] && len(data) > 0 && data[0] == 0x88, "expected :status 200 on stream %d", id)
				headers[request] = true
				continue
			}
			require(kind == 0 && flags&1 != 0 && !done[request] && headers[request], "unexpected HTTP/2 frame on stream %d", id)
			checkSum(index, request, data)
			done[request] = true
			completed++
		}
		conn.Close()
	}
	fmt.Println("HTTP/2 passed 256 connections with 100 streams each")
}

func verifyStreamWindow(peers []*peer, first int) {
	// Drain each connection independently so its ACKs and probes can make
	// progress while another connection is waiting for lost data.
	var window sync.WaitGroup
	for index, p := range peers {
		window.Go(func() {
			p.deadline = time.Now().Add(3 * timeout)
			check(p.socket.SetWriteDeadline(p.deadline))
			for packet := range 4 {
				var frames []byte
				for offset := range 16 {
					request := packet*16 + offset
					frames = append(frames, requestStream(first+4*request, streamPath(index, request))...)
				}
				p.sendData(frames)
			}
			for request, r := range p.responses(first, 64, false) {
				checkSum(index, request, r.body(245))
			}
		})
	}
	window.Wait()
}

func verifyHTTP3Connections(s listeners) {
	peers := make([]*peer, 64)
	for index := range peers {
		p := openQUIC(s)
		p.sendData([]byte{10, 2, 3, 0, 4, 0})
		peers[index] = p
	}
	verifyStreamWindow(peers, 0)
	probes := 0
	for _, p := range peers {
		probes += p.probes
		p.send(application, []byte{29, 0, 0})
		p.socket.Close()
	}
	fmt.Printf("HTTP/3 passed 64 connections with 64 streams each (%d client probes)\n", probes)
}
