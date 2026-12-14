package main

import (
	"crypto/rand"
	"crypto/rsa"
	"crypto/x509"
	"crypto/x509/pkix"
	"encoding/pem"
	"math/big"
	"net"
	"os"
	"path/filepath"
	"time"
)

type identity struct {
	certificate, key string
	roots            *x509.CertPool
	leaf             []byte
	private          *rsa.PrivateKey
}

func writePEM(path, label string, der []byte) {
	file, err := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	check(err)
	err = pem.Encode(file, &pem.Block{Type: label, Bytes: der})
	closed := file.Close()
	check(err)
	check(closed)
}

// newIdentity creates a test certificate and key inside a fresh private directory.
func newIdentity(directory string, bits int) identity {
	private, err := rsa.GenerateKey(rand.Reader, bits)
	check(err)
	serial, err := rand.Int(rand.Reader, new(big.Int).Lsh(big.NewInt(1), 128))
	check(err)
	now := time.Now()
	template := &x509.Certificate{
		SerialNumber:          serial.Add(serial, big.NewInt(1)),
		Subject:               pkix.Name{CommonName: "localhost"},
		DNSNames:              []string{"localhost"},
		IPAddresses:           []net.IP{net.IPv4(127, 0, 0, 1), net.IPv6loopback},
		NotBefore:             now.Add(-time.Minute),
		NotAfter:              now.Add(48 * time.Hour),
		KeyUsage:              x509.KeyUsageDigitalSignature,
		ExtKeyUsage:           []x509.ExtKeyUsage{x509.ExtKeyUsageServerAuth},
		BasicConstraintsValid: true,
	}
	der, err := x509.CreateCertificate(rand.Reader, template, template, &private.PublicKey, private)
	check(err)
	parsed, err := x509.ParseCertificate(der)
	check(err)
	key, err := x509.MarshalPKCS8PrivateKey(private)
	check(err)
	check(os.Mkdir(directory, 0700))
	result := identity{filepath.Join(directory, "server.crt"), filepath.Join(directory, "server.key"), x509.NewCertPool(), der, private}
	writePEM(result.certificate, "CERTIFICATE", der)
	writePEM(result.key, "PRIVATE KEY", key)
	result.roots.AddCert(parsed)
	return result
}
