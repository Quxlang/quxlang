// Command verify exercises the Quxlang HTTP Arena server over loopback.
package main

import (
	"bufio"
	"context"
	"crypto/tls"
	"crypto/x509"
	"flag"
	"fmt"
	"log"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

const timeout = 10 * time.Second

type listeners struct {
	identity
	plain, secure, h2c, h2, h3 string
}

var (
	server        = flag.String("server", "", "Quxlang server executable")
	dataset       = flag.String("dataset", "dataset.json", "50-item dataset")
	destination   = flag.String("identity", "", "only generate a certificate and key in this new directory")
	arenaStreams  = flag.Bool("arena-streams", false, "also exercise multiplexed HTTP/2 and HTTP/3 across many connections")
	work          string
	process       *exec.Cmd
	reportFailure sync.Once
)

func stop() {
	if process != nil {
		_ = process.Process.Kill()
		_ = process.Wait()
		process = nil
	}
}

func cleanup() {
	stop()
	if work != "" {
		if err := os.RemoveAll(work); err != nil {
			log.Print(err)
		}
	}
}

func require(valid bool, format string, args ...any) {
	if !valid {
		reportFailure.Do(func() {
			cleanup()
			log.Fatalf(format, args...)
		})
	}
}

func check(err error) {
	if err != nil {
		require(false, "%v", err)
	}
}

func launch(id identity, workers, partitions string, headerBudget ...string) listeners {
	stop()
	args := []string{id.certificate, id.key, *dataset, "0", "0", "0", "0", workers, partitions,
		"local", filepath.Join(work, "assets")}
	command := exec.Command(*server, append(args, headerBudget...)...)
	command.Stderr = os.Stderr
	out, err := command.StdoutPipe()
	check(err)
	check(command.Start())
	process = command
	deadline := time.AfterFunc(timeout, func() { _ = command.Process.Kill() })
	line, err := bufio.NewReader(out).ReadString('\n')
	deadline.Stop()
	check(err)
	fields := strings.Fields(line)
	require(len(fields) == 6 && fields[0] == "Listening", "server startup failed: %s", line)
	for i, port := range fields[1:] {
		fields[i+1] = net.JoinHostPort("127.0.0.1", port)
	}
	return listeners{id, fields[1], fields[2], fields[3], fields[4], fields[5]}
}

func (id identity) tlsConfig(protocol string) *tls.Config {
	return &tls.Config{ServerName: "localhost", RootCAs: id.roots, MinVersion: tls.VersionTLS13, NextProtos: []string{protocol}}
}

func (s listeners) connect(address, protocol string) net.Conn {
	socket, err := net.DialTimeout("tcp", address, timeout)
	check(err)
	check(socket.SetDeadline(time.Now().Add(timeout)))
	if protocol == "" {
		return socket
	}
	secure := tls.Client(socket, s.tlsConfig(protocol))
	check(secure.Handshake())
	state := secure.ConnectionState()
	require(state.Version == tls.VersionTLS13 && state.NegotiatedProtocol == protocol, "unexpected TLS negotiation")
	require(state.CipherSuite == tls.TLS_AES_128_GCM_SHA256 || state.CipherSuite == tls.TLS_CHACHA20_POLY1305_SHA256,
		"unexpected cipher suite %s", tls.CipherSuiteName(state.CipherSuite))
	return secure
}

func rejectCredentials(certificate, key string) {
	ctx, cancel := context.WithTimeout(context.Background(), timeout)
	defer cancel()
	command := exec.CommandContext(ctx, *server, certificate, key, *dataset, "0", "0", "0", "0")
	err := command.Run()
	require(err != nil && ctx.Err() == nil && command.ProcessState != nil && command.ProcessState.ExitCode() == 1,
		"server must reject invalid signing credentials for %s", key)
}

func verifyKeys(id identity) {
	other := newIdentity(filepath.Join(work, "3072"), 3072)
	defer stop()
	rejectCredentials(id.certificate, other.key)
	// The last integer of a two-prime PKCS #1 private key is the CRT coefficient.
	invalid := x509.MarshalPKCS1PrivateKey(id.private)
	invalid[len(invalid)-1] ^= 1
	corrupt := filepath.Join(work, "wrong-coefficient.key")
	writePEM(corrupt, "RSA PRIVATE KEY", invalid)
	rejectCredentials(id.certificate, corrupt)
	other.key = filepath.Join(work, "pkcs1.key")
	writePEM(other.key, "RSA PRIVATE KEY", x509.MarshalPKCS1PrivateKey(other.private))
	// Non-word-aligned moduli exercise both possible EMSA-PSS encoding lengths.
	for _, pair := range []identity{
		other,
		newIdentity(filepath.Join(work, "2053"), 2053),
		newIdentity(filepath.Join(work, "4096"), 4096),
		newIdentity(filepath.Join(work, "4097"), 4097),
	} {
		s := launch(pair, "1", "1")
		socket := s.connect(s.secure, "http/1.1")
		socket.Close()
		stop()
	}
	fmt.Println("RSA identity checks passed")
}

func main() {
	flag.Parse()
	if *destination != "" {
		id := newIdentity(*destination, 2048)
		fmt.Println(id.certificate, id.key)
		return
	}
	require(*server != "", "specify -server or -identity")
	directory, err := os.MkdirTemp("", "http-arena-")
	check(err)
	work = directory
	defer cleanup()
	id := newIdentity(filepath.Join(work, "localhost Ω"), 2048)
	check(os.Mkdir(filepath.Join(work, "assets"), 0700))
	s := launch(id, "4", "4")
	verifyHTTP1(s)
	verifyWebSocket(s)
	verifyHTTP2(s)
	verifyAssets(s)
	verifyTLS(s)
	verifyQUICRouting(s)
	verifyHTTP3(s)
	verifyHTTP3Errors(s)
	verifyHTTP3Credit(s)
	verifyHTTP3Upload(s)
	verifyHTTP3Path(s, false)
	verifyHTTP3Path(s, true)
	verifyHTTP3Backlog(s)
	if *arenaStreams {
		verifyHTTP2Connections(s)
		verifyHTTP3Connections(s)
	}
	verifyHeaderBudget(id)
	stop()
	verifyKeys(id)
	fmt.Println("All checks passed")
}
