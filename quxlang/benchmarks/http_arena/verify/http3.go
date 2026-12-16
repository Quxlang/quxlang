package main

import (
	"bytes"
	"fmt"
	"strconv"
)

// These requests use static QPACK indexes and uncompressed literal values.
func requestHeaders(method byte, path string, additional ...[]byte) []byte {
	headers := join([]byte{0, 0, method, 0xd7, 0x50}, vector(1, []byte("localhost")), []byte{0x51}, vector(1, []byte(path)))
	for _, line := range additional {
		headers = append(headers, line...)
	}
	return join([]byte{1}, field(headers))
}

func requestStream(stream int, path string, additional ...[]byte) []byte {
	return join([]byte{11}, integer(stream), field(requestHeaders(0xd1, path, additional...)))
}

type fragments struct {
	prefix []byte
	queued map[int][]byte
	end    int
}

// scope identifies the triggering transport frame or the affected request stream.
type quicFailure struct {
	kind, code, scope int
}

func (f *fragments) insert(offset int, data []byte, fin bool) {
	if fin {
		f.end = offset + len(data)
	}
	if offset < len(f.prefix) {
		return
	}
	f.queued[offset] = data
	for len(f.queued[len(f.prefix)]) > 0 {
		part := f.queued[len(f.prefix)]
		delete(f.queued, len(f.prefix))
		f.prefix = append(f.prefix, part...)
	}
}

// receiveApplication applies transport credit and retires acknowledged packets.
// A stream callback can discard a packet to exercise retransmission.
func (p *peer) receiveApplication(consume func(packet, stream, offset int, data []byte, fin bool) bool) {
	level, n, frames := p.receive()
	require(level == application, "expected an application packet")
	ack := false
	for len(frames) > 0 {
		kind := frames.integer()
		switch {
		case kind == 0:
		case kind == 2:
			p.outstanding = frames.acknowledge(p.outstanding)
		case kind == 1 || kind == 30:
			ack = true
		case kind == 4 || kind == 28 || kind == 29:
			failure := quicFailure{kind: kind}
			if kind == 4 {
				failure.scope = frames.integer()
				failure.code = frames.integer()
				require(frames.integer() == 0, "unexpected response bytes preceding RESET_STREAM")
				ack = true
			} else {
				failure.code = frames.integer()
				if kind == 28 {
					failure.scope = frames.integer()
				}
				frames.field()
			}
			require(p.expectedFailure != nil && *p.expectedFailure == failure,
				"QUIC failure %+v, expected %+v", failure, p.expectedFailure)
			p.expectedFailure = nil
			if kind != 4 {
				return
			}
		case kind == 16:
			p.connectionLimit = max(p.connectionLimit, frames.integer())
			ack = true
		case kind == 18 || kind == 19:
			frames.integer()
			ack = true
		case kind == 17:
			stream := frames.integer()
			p.streamLimits[stream] = max(p.streamLimits[stream], frames.integer())
			ack = true
		case kind >= 8 && kind <= 15:
			id := frames.integer()
			offset := 0
			if kind&4 != 0 {
				offset = frames.integer()
			}
			size := len(frames)
			if kind&2 != 0 {
				size = frames.integer()
			}
			part := frames.take(size)
			if id == 3 {
				require(bytes.HasPrefix(part, []byte{0, 4}), "missing control stream settings")
			} else {
				require(consume != nil, "unexpected response on stream %d before FIN", id)
				if !consume(n, id, offset, part, kind&1 != 0) {
					return
				}
			}
			ack = true
		default:
			require(false, "unexpected QUIC frame %d", kind)
		}
	}
	if ack {
		p.send(application, join([]byte{2}, integer(n), []byte{0, 0, 0}))
	}
}

// Dropping the packet at its first response frame also discards any streams that follow.
func (p *peer) responses(first, count int, drop bool) []fragments {
	results := make([]fragments, count)
	for i := range results {
		results[i] = fragments{queued: make(map[int][]byte), end: -1}
	}
	lostPacket, lostStream := -1, -1
	recovered := false
	pending := count
	for pending > 0 {
		p.receiveApplication(func(n, id, offset int, part []byte, fin bool) bool {
			if id < first {
				return true
			}
			require(id%4 == 0 && id < first+4*count, "unexpected stream %d", id)
			result := &results[(id-first)/4]
			if drop && lostPacket < 0 {
				require(offset == 0, "expected a response starting at offset zero")
				lostPacket, lostStream = n, id
				return false
			}
			if id == lostStream && offset == 0 && n != lostPacket {
				recovered = true
			}
			if len(result.prefix) != result.end {
				result.insert(offset, part, fin)
				if len(result.prefix) == result.end {
					pending--
				}
			}
			return true
		})
	}
	require(!drop || recovered, "missing retransmission")
	return results
}

func (f fragments) response() ([]byte, []byte) {
	data := wire(f.prefix)
	require(data.integer() == 1, "expected an HTTP/3 HEADERS frame")
	fields := data.field()
	require(data.integer() == 0, "expected an HTTP/3 DATA frame")
	body := data.field()
	require(len(data) == 0, "unexpected trailing HTTP/3 frames")
	return fields, body
}

func (f fragments) body(media ...byte) []byte {
	fields, body := f.response()
	require(len(fields) >= 34 && bytes.HasPrefix(fields, []byte{0, 0, 217, 86, 29}), "unexpected HTTP/3 status or date %x", fields)
	verifyDate(string(fields[5:34]))
	expected := join(media, []byte{84}, vector(1, []byte(strconv.Itoa(len(body)))))
	require(bytes.Equal(fields[34:], expected), "unexpected HTTP/3 representation fields %x", fields)
	return body
}

// Each fragment waits for its acknowledgement to keep the loopback UDP queue short.
func (p *peer) upload(path string, body []byte) {
	control := []byte{0, 4, 0}
	p.sendData(join([]byte{10, 2}, field(control)))
	request := join(requestHeaders(0xd4, path), []byte{0}, field(body))
	for offset := 0; offset < len(request); {
		end := min(len(request), offset+1000)
		for end > max(p.requestLimit, p.streamLimits[0]) || end+len(control) > p.connectionLimit {
			p.receiveApplication(nil)
		}
		kind := byte(14)
		if end == len(request) {
			kind |= 1
		}
		// Gaps between fragments force the server to encode multiple ACK ranges
		// even when the first response packet carries a full STREAM frame.
		p.next[application]++
		p.sendData(join([]byte{kind, 0}, integer(offset), field(request[offset:end])))
		offset = end
		if offset < len(request) {
			for len(p.outstanding) != 0 {
				p.receiveApplication(nil)
			}
		}
	}
}

// Zero initial credit leaves every response pending until its MAX_STREAM_DATA frame arrives.
func verifyHTTP3Credit(s listeners) {
	p, handshake := startQUIC(s, randomBytes(8), 0, minimumDatagramSize)
	defer p.socket.Close()
	p.completeQUIC(s, handshake, 0)
	p.sendData([]byte{10, 2, 3, 0, 4, 0})
	const streams = 32
	for index := range streams {
		p.sendData(requestStream(4*index, fmt.Sprintf("/baseline2?a=%d&b=1", index)))
		for len(p.outstanding) != 0 {
			p.receiveApplication(nil)
		}
	}
	for index := streams - 1; index >= 0; index-- {
		id := index * 4
		p.sendData(join([]byte{17}, integer(id), integer(1024)))
		reply := p.responses(id, 1, false)[0]
		require(string(reply.body(245)) == strconv.Itoa(index+1), "incorrect HTTP/3 response on stream %d", id)
	}
	p.send(application, []byte{29, 0, 0})
	fmt.Println("HTTP/3 passed selective credit updates on 32 blocked streams")
}

// A single decimal body spans the initial connection and stream windows.
func verifyHTTP3Upload(s listeners) {
	p := openQUIC(s)
	defer p.socket.Close()
	body := append(bytes.Repeat([]byte("0"), 1<<20), '7')
	p.upload("/baseline2?a=10&b=35", body)
	require(string(p.responses(0, 1, false)[0].body(245)) == "52", "incorrect HTTP/3 upload result")
	p.send(application, []byte{29, 0, 0})
	fmt.Println("HTTP/3 upload passed across successive connection and stream windows")
}

// A peer can lose the probe itself or every large packet after a successful
// probe. The server must deliver the entire echo in both cases.
func verifyHTTP3Path(s listeners, confirm bool) {
	const limit = 1360
	p, h := startQUIC(s, randomBytes(8), 65536, limit)
	defer p.socket.Close()
	p.completeQUIC(s, h, 0)
	if confirm {
		for !p.probeReceived {
			p.receiveApplication(nil)
		}
	}
	p.discardLarge = true
	body := randomBytes(13000)
	p.upload("/echo", body)
	media := join([]byte{95, 29}, vector(1, []byte("application/octet-stream")))
	reply := p.responses(0, 1, false)[0]
	if confirm {
		require(p.discarded > 0, "server did not use its confirmed path size")
	} else {
		require(p.discarded == 1, "expected only the path probe above the base size, got %d packets", p.discarded)
	}
	require(bytes.Equal(reply.body(media...), body), "corrupt HTTP/3 response after path size reduction")
	p.send(application, []byte{29, 0, 0})
	fmt.Printf("HTTP/3 delivered a complete echo despite lost large packets (probe confirmed=%t)\n", confirm)
}

// Grant enough credit for a response that spans several thousand datagrams.
func verifyHTTP3Backlog(s listeners) {
	p := openQUIC(s)
	defer p.socket.Close()
	body := randomBytes(2 << 20)
	credit := integer(len(body) + 4096)
	p.sendData(join([]byte{16}, credit, []byte{17, 0}, credit))
	p.upload("/echo", body)
	media := join([]byte{95, 29}, vector(1, []byte("application/octet-stream")))
	echo := p.responses(0, 1, false)[0].body(media...)
	require(bytes.Equal(echo, body), "incorrect HTTP/3 binary echo")
	p.send(application, []byte{29, 0, 0})
	fmt.Println("HTTP/3 passed a 2 MiB binary echo across the retransmission queue")
}

// A third client leaves before its handshake flight arrives. An asynchronous
// port-unreachable indication must not end the other two clients' handshakes.
func verifyQUICRouting(s listeners) {
	destination := randomBytes(20)
	left, first := startQUIC(s, destination, 65536, minimumDatagramSize)
	defer left.socket.Close()
	right, second := startQUIC(s, destination, 65536, minimumDatagramSize)
	defer right.socket.Close()
	left.send(initial, join([]byte{6, 0}, field(first.transcript[:32])))
	departed, hello := startQUIC(s, destination, 65536, minimumDatagramSize)
	departed.send(initial, join([]byte{6, 0}, field(hello.transcript)))
	check(departed.socket.Close())
	right.send(initial, join([]byte{6, 0}, field(second.transcript[:32])))
	left.completeQUIC(s, first, 32)
	right.completeQUIC(s, second, 32)
	require(!bytes.Equal(left.remote, right.remote), "duplicate server connection ID")
	left.sendData([]byte{10, 2, 3, 0, 4, 0})
	left.sendData(requestStream(0, "/baseline2?a=10&b=3"))
	require(string(left.responses(0, 1, false)[0].body(245)) == "13", "incorrect first response")
	left.send(application, []byte{29, 0, 0})
	right.sendData([]byte{10, 2, 3, 0, 4, 0})
	right.sendData(requestStream(0, "/baseline2?a=20&b=9"))
	require(string(right.responses(0, 1, false)[0].body(245)) == "29", "incorrect second response")
	right.send(application, []byte{29, 0, 0})
	fmt.Println("QUIC routing passed with overlapping client-chosen IDs and a departing peer")
}

func verifyHTTP3(s listeners) {
	p := openQUIC(s)
	defer p.socket.Close()
	p.sendData([]byte{10, 2, 3, 0, 4, 0})
	p.sendData(requestStream(0, "/baseline2?a=10&b=35"))
	require(string(p.responses(0, 1, false)[0].body(245)) == "45", "incorrect HTTP/3 sum")
	p.sendData(requestStream(4, "/json/50?m=6"))
	verifyJSON(p.responses(4, 1, true)[0].body(238), 50, 6)
	// The first body spans three DATA frames, including an empty middle frame.
	// The other streams carry a bodyless request and a single DATA frame.
	left := join(requestHeaders(0xd4, "/baseline2?a=1&b=2", []byte{0x54, 1, '2'}), []byte{0, 1, '4', 0, 0, 0, 1, '0'})
	right := join(requestHeaders(0xd4, "/baseline2?a=5&b=6", []byte{0x54, 1, '1'}), []byte{0}, field([]byte("9")))
	p.sendData(join([]byte{11, 8}, field(left), requestStream(12, "/baseline2?a=7&b=8"), []byte{11, 16}, field(right)))
	expected := [...]string{"43", "15", "20"}
	for index, reply := range p.responses(8, len(expected), true) {
		require(string(reply.body(245)) == expected[index], "incorrect HTTP/3 reply after packet loss on stream %d", 8+4*index)
	}
	// Three windows exercise stream retirement and replenishment of stream credit.
	for window := range 3 {
		first := 20 + 256*window
		verifyStreamWindow([]*peer{p}, first)
	}
	p.send(application, []byte{29, 0, 0})
	fmt.Println("QUIC v1, HTTP/3 multiplexing and packet recovery passed")
}

func verifyHTTP3Errors(s listeners) {
	// An unsupported transport frame in a protected Initial elicits a transport close.
	initialPeer, _ := startQUIC(s, randomBytes(8), 65536, minimumDatagramSize)
	defer initialPeer.socket.Close()
	initialPeer.send(initial, []byte{31})
	level, _, frames := initialPeer.receive()
	require(level == initial && frames.integer() == 28 && frames.integer() == 7 && frames.integer() == 31,
		"expected an Initial FRAME_ENCODING_ERROR")

	for _, test := range []struct {
		frames  []byte
		failure quicFailure
	}{
		{[]byte{11, 3, 0}, quicFailure{28, 5, 11}},                          // peer's send-only stream
		{[]byte{10, 2, 4, 0, 4, 1, 1}, quicFailure{29, 0x106, 0}},           // incomplete SETTINGS parameter
		{[]byte{11, 0, 2, 0, 0}, quicFailure{29, 0x105, 0}},                 // DATA before HEADERS
		{[]byte{11, 0, 5, 1, 3, 0, 0, 128}, quicFailure{29, 0x200, 0}},      // dynamic index with zero capacity
		{requestStream(0, "/spec", []byte{0xd1}), quicFailure{4, 0x10e, 0}}, // duplicate method
	} {
		p := openQUIC(s)
		p.expectedFailure = &test.failure
		p.sendData(test.frames)
		for p.expectedFailure != nil {
			p.receiveApplication(nil)
		}
		if test.failure.kind == 4 {
			p.sendData(requestStream(4, "/baseline2?a=7&b=9"))
			require(string(p.responses(4, 1, false)[0].body(245)) == "16", "request reset affected another stream")
			p.send(application, []byte{29, 0, 0})
		}
		check(p.socket.Close())
	}
	fmt.Println("QUIC transport errors, HTTP/3 connection errors and request stream isolation passed")
}
