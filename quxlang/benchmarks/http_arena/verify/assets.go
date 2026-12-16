package main

import (
	"bytes"
	"compress/gzip"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
)

// A single TLS connection must observe file replacements and negotiate encodings on every stream.
func verifyAssets(s listeners) {
	path := filepath.Join(work, "assets", "main.css")
	content := bytes.Repeat([]byte("body { color: red }\n"), 8000)
	check(os.WriteFile(path, content, 0600))
	var compressed bytes.Buffer
	encoder := gzip.NewWriter(&compressed)
	_, err := encoder.Write(content)
	check(err)
	check(encoder.Close())

	transport := &http.Transport{ForceAttemptHTTP2: true, DisableCompression: true,
		MaxConnsPerHost: 1, TLSClientConfig: s.tlsConfig("h2")}
	defer transport.CloseIdleConnections()
	client := &http.Client{Transport: transport, Timeout: timeout}
	fetch := func(name, accept, encoding string, status int, expected []byte) {
		request, err := http.NewRequest("GET", "https://"+s.h2+"/static/"+name, nil)
		check(err)
		request.Header.Set("Accept-Encoding", accept)
		response, err := client.Do(request)
		check(err)
		defer response.Body.Close()
		body, err := io.ReadAll(response.Body)
		check(err)
		require(response.ProtoMajor == 2 && response.StatusCode == status, "asset %q returned %s %s",
			name, response.Proto, response.Status)
		if status == 200 {
			require(response.Header.Get("Content-Type") == "text/css" && response.Header.Get("Content-Encoding") == encoding &&
				response.Header.Get("Vary") == "Accept-Encoding" && response.ContentLength == int64(len(expected)) &&
				bytes.Equal(body, expected), "asset %q with %q returned incorrect headers or contents", name, accept)
		}
	}
	fetch("main.css", "identity", "", 200, content)
	fetch("main.css", "identity", "", 200, content)
	fetch("main.css", "br, gzip", "", 200, content)
	check(os.WriteFile(path+".gz", compressed.Bytes(), 0600))
	fetch("main.css", "br;q=1, gzip;q=0.8", "gzip", 200, compressed.Bytes())
	verifyQUICAsset(s, compressed.Bytes())
	fetch("main.css", "gzip", "gzip", 200, compressed.Bytes())
	fetch("main.css", "gzip;q=0, *;q=0", "", 406, nil)
	changed := bytes.ReplaceAll(content, []byte("red"), []byte("tan"))
	check(os.WriteFile(path, changed, 0600))
	compressed.Reset()
	encoder.Reset(&compressed)
	_, err = encoder.Write(changed)
	check(err)
	check(encoder.Close())
	check(os.WriteFile(path+".gz", compressed.Bytes(), 0600))
	fetch("main.css", "identity", "", 200, changed)
	fetch("main.css", "gzip", "gzip", 200, compressed.Bytes())
	check(os.WriteFile(path+".new", content, 0600))
	check(os.Rename(path+".new", path))
	fetch("main.css", "identity", "", 200, content)
	check(os.Remove(path))
	fetch("main.css", "gzip", "", 404, nil)
	check(os.Remove(path + ".gz"))
	check(os.WriteFile(path, changed, 0600))
	fetch("main.css", "br, gzip", "", 200, changed)
	large := bytes.Repeat([]byte("a"), 4*1024*1024+13)
	check(os.WriteFile(path, large, 0600))
	fetch("main.css", "identity", "", 200, large)
	for _, name := range []string{"missing.css", "../main.css", "%2e%2e%2fmain.css", ".hidden", "NUL.css"} {
		fetch(name, "", "", 404, nil)
	}
	fmt.Println("HTTP/2 static assets, replacement and HTTP/3 content negotiation passed")
}

// QPACK static name index 31 carries the same coding preferences as the load generator.
func verifyQUICAsset(s listeners, expected []byte) {
	p := openQUIC(s)
	defer p.socket.Close()
	p.sendData([]byte{10, 2, 3, 0, 4, 0})
	accept := join([]byte{0x5f, 16}, vector(1, []byte("br;q=1, gzip;q=0.8")))
	p.sendData(requestStream(0, "/static/main.css", accept))
	fields, body := p.responses(0, 1, false)[0].response()
	require(bytes.HasPrefix(fields, []byte{0, 0, 217}) && bytes.Equal(body, expected),
		"HTTP/3 static request did not return the selected file")
	p.send(application, []byte{29, 0, 0})
}
