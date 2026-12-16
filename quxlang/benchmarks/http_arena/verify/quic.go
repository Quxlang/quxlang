package main

import (
	"bytes"
	"crypto/aes"
	"crypto/cipher"
	"crypto/tls"
	"encoding/binary"
	"net"
	"slices"
	"time"
)

func integer(n int) []byte {
	switch {
	case n < 64:
		return []byte{byte(n)}
	case n < 16384:
		return binary.BigEndian.AppendUint16(nil, 0x4000|uint16(n))
	default:
		return binary.BigEndian.AppendUint32(nil, 0x80000000|uint32(n))
	}
}

func field(b []byte) []byte { return join(integer(len(b)), b) }

func (w *wire) integer() int {
	require(len(*w) > 0, "missing QUIC integer")
	width := 1 << ((*w)[0] >> 6)
	return w.number(width) & ((1 << (8*width - 2)) - 1)
}

func (w *wire) field() wire { return w.take(w.integer()) }

type packetKeys struct {
	traffic
	header cipher.Block
}

func quicKeys(secret []byte) packetKeys {
	header, err := aes.NewCipher(expand(secret, "quic hp", nil, 16))
	check(err)
	return packetKeys{protect(secret, "quic "), header}
}

func (keys packetKeys) mask(packet []byte, offset int, unprotect bool) int {
	require(len(packet) >= offset+20, "short protected packet")
	var mask [16]byte
	keys.header.Encrypt(mask[:], packet[offset+4:offset+20])
	bits := byte(0x1f)
	if packet[0]&0x80 != 0 {
		bits = 0xf
	}
	width := 4
	if unprotect {
		width = 1 + int((packet[0]^mask[0])&3)
	}
	packet[0] ^= mask[0] & bits
	for i := range width {
		packet[offset+i] ^= mask[i+1]
	}
	return width
}

const (
	initial        = 0
	handshakeLevel = 1
	application    = 2
)

type transmission struct {
	number int
	frames []byte
}

type peer struct {
	datagramLimit                 int
	probeReceived                 bool
	discardLarge                  bool
	discarded                     int
	socket                        net.Conn
	datagram                      [65535]byte
	deadline                      time.Time
	outstanding                   []transmission
	probes                        int
	local, remote                 []byte
	sendKeys, receiveKeys         [3]packetKeys
	next                          [3]uint64
	connectionLimit, requestLimit int
	streamLimits                  map[int]int
	expectedFailure               *quicFailure
}

func (p *peer) install(level int, client, server []byte) {
	p.sendKeys[level] = quicKeys(client)
	p.receiveKeys[level] = quicKeys(server)
}

func (p *peer) send(level int, frames []byte) int {
	keys := p.sendKeys[level]
	n := p.next[level]
	p.next[level]++
	var header []byte
	if level == application {
		header = join([]byte{0x43}, p.remote)
	} else {
		first := byte(0xe3)
		if level == initial {
			first = 0xc3
		}
		header = join([]byte{first, 0, 0, 0, 1}, vector(1, p.remote), vector(1, p.local))
		if level == initial {
			header = append(header, 0)
			frames = append(frames, make([]byte, 1200-len(header)-2-4-16-len(frames))...)
		}
		header = binary.BigEndian.AppendUint16(header, 0x4000|uint16(4+len(frames)+16))
	}
	offset := len(header)
	header = binary.BigEndian.AppendUint32(header, uint32(n))
	packet := keys.aead.Seal(header, keys.nonce(n), frames, header)
	keys.mask(packet, offset, false)
	send(p.socket, packet)
	return int(n)
}

// Keep stream and flow-control data until an ACK covers its packet number.
func (p *peer) sendData(frames []byte) {
	number := p.send(application, frames)
	p.outstanding = append(p.outstanding, transmission{number, frames})
}

const minimumDatagramSize = 1200

// Probe with fresh packet numbers when the loopback UDP queue loses a request.
// Backoff never extends the deadline for completing the exchange.
func (p *peer) readDatagram() []byte {
	for interval := time.Second; ; interval *= 2 {
		deadline := p.deadline
		if probe := time.Now().Add(interval); len(p.outstanding) != 0 && probe.Before(deadline) {
			deadline = probe
		}
		check(p.socket.SetReadDeadline(deadline))
		size, err := p.socket.Read(p.datagram[:])
		if err == nil {
			require(size <= p.datagramLimit, "received %d bytes with a QUIC UDP payload limit of %d", size, p.datagramLimit)
			return p.datagram[:size]
		}
		failure, ok := err.(net.Error)
		require(ok && failure.Timeout() && deadline.Before(p.deadline) && time.Now().Before(p.deadline),
			"%v with %d unacknowledged packets after %d probes", err, len(p.outstanding), p.probes)
		for i := range min(2, len(p.outstanding)) {
			item := &p.outstanding[i]
			item.number = p.send(application, item.frames)
			p.probes++
		}
	}
}

// The server transmits one protected packet per datagram. This exchange stays
// within the first packet number range of each encryption level.
func (p *peer) receive() (int, int, wire) {
	packet := p.readDatagram()
	for p.discardLarge && len(packet) > minimumDatagramSize {
		p.discarded++
		packet = p.readDatagram()
	}
	data := wire(packet)
	first := data.number(1)
	level := application
	var source []byte
	if first&0x80 != 0 {
		require(data.number(4) == 1, "unexpected QUIC version")
		require(bytes.Equal(data.vector(1), p.local), "unexpected destination connection ID")
		source = data.vector(1)
		switch first & 0x30 {
		case 0:
			level = initial
			data.field()
		case 0x20:
			level = handshakeLevel
		default:
			require(false, "unexpected header type")
		}
		require(data.integer() == len(data), "unexpected QUIC packet length")
	} else {
		require(bytes.Equal(data.take(len(p.local)), p.local), "incorrect short header")
	}
	keys := p.receiveKeys[level]
	require(keys.header != nil, "unexpected encryption level %d", level)
	offset := len(packet) - len(data)
	width := keys.mask(packet, offset, true)
	number := data.number(width)
	payload, err := keys.aead.Open(nil, keys.nonce(uint64(number)), data, packet[:offset+width])
	check(err)
	if level == initial {
		p.remote = bytes.Clone(source)
	}
	if level == application && len(packet) > minimumDatagramSize && !p.probeReceived {
		require(len(packet) == p.datagramLimit, "unexpected QUIC path probe length %d", len(packet))
		require(len(payload) > 0 && payload[0] == 1 && bytes.Equal(payload[1:], make([]byte, len(payload)-1)), "expected a PING and padding")
		p.probeReceived = true
	}
	return level, number, payload
}

// ACK ranges are inclusive and descend from the largest acknowledged number.
func (w *wire) acknowledge(outstanding []transmission) []transmission {
	high := w.integer()
	w.integer()
	ranges := w.integer()
	for {
		low := high - w.integer()
		require(low >= 0, "invalid QUIC acknowledgement range")
		outstanding = slices.DeleteFunc(outstanding, func(item transmission) bool {
			return item.number >= low && item.number <= high
		})
		if ranges == 0 {
			return outstanding
		}
		high = low - w.integer() - 2
		ranges--
	}
}

func (p *peer) readCrypto(level int) []byte {
	var message []byte
	for {
		epoch, _, payload := p.receive()
		require(epoch == level, "unexpected CRYPTO level")
		for len(payload) > 0 {
			switch kind := payload.integer(); kind {
			case 0, 1:
			case 2:
				payload.acknowledge(nil)
			case 6:
				offset := payload.integer()
				block := payload.field()
				require(offset == len(message), "unexpected CRYPTO offset %d", offset)
				message = append(message, block...)
			default:
				require(false, "unexpected handshake frame %d", kind)
			}
		}
		if level == initial && len(message) != 0 {
			return message
		}
		if len(message) >= 36 && bytes.Equal(message[len(message)-36:len(message)-32], []byte{20, 0, 0, 32}) {
			return message
		}
	}
}

func startQUIC(s listeners, destination []byte, responseWindow, datagramLimit int) (*peer, *handshake) {
	socket, err := net.DialTimeout("udp", s.h3, timeout)
	check(err)
	p := &peer{socket: socket, deadline: time.Now().Add(timeout), local: randomBytes(8), remote: destination, datagramLimit: datagramLimit}
	check(socket.SetWriteDeadline(p.deadline))
	salt := encoded("38762cf7f55934b34d179ae6a4c80cadccbb7f0a")
	secret := extract(p.remote, salt)
	p.install(initial, expand(secret, "client in", nil, 32), expand(secret, "server in", nil, 32))
	params := join(integer(15), field(p.local), integer(3), field(integer(p.datagramLimit)))
	for i, value := range []int{1 << 20, responseWindow, 65536, 65536, 64, 8} {
		params = join(params, integer(i+4), field(integer(value)))
	}
	return p, begin("h3", params, tls.TLS_AES_128_GCM_SHA256)
}

func (p *peer) completeQUIC(s listeners, h *handshake, offset int) {
	p.send(initial, join([]byte{6}, integer(offset), field(h.transcript[offset:])))
	h.receiveHello(p.readCrypto(initial))
	p.install(handshakeLevel, h.clientHandshake, h.serverHandshake)
	proof := h.authenticate(s.identity, p.readCrypto(handshakeLevel))
	p.streamLimits = make(map[int]int)
	for len(h.parameters) != 0 {
		id := h.parameters.integer()
		value := h.parameters.field()
		switch id {
		case 4:
			p.connectionLimit = value.integer()
		case 6:
			p.requestLimit = value.integer()
		}
	}
	p.install(application, h.clientApp, h.serverApp)
	p.send(handshakeLevel, join([]byte{6, 0}, field(proof)))
}

func openQUIC(s listeners) *peer {
	p, h := startQUIC(s, randomBytes(8), 65536, minimumDatagramSize)
	p.completeQUIC(s, h, 0)
	return p
}
