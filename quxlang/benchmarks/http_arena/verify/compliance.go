package main

import (
	"bytes"
	"io"
	"net/http"
	"strings"
	"time"
)

func verifyDate(value string) {
	stamp, err := time.Parse(http.TimeFormat, value)
	check(err)
	require(stamp.Format(http.TimeFormat) == value && time.Since(stamp).Abs() < time.Minute, "stale or invalid Date %q", value)
}

// verifyCompliance exercises the same routes on each HTTP/1.1 and HTTP/2 listener.
func verifyCompliance(client *http.Client, origin string, protocol int) {
	payload := make([]byte, 65536)
	for i := range payload {
		payload[i] = byte(i)
	}
	for _, test := range []struct {
		method, path  string
		data          []byte
		unknownLength bool
	}{
		{"GET", "/spec", nil, false},
		{"HEAD", "/spec", nil, false},
		{"OPTIONS", "/spec", payload[:37], false},
		{"POST", "/spec", nil, false},
		{"POST", "/spec", payload[:1], false},
		{"POST", "/spec", payload, false},
		{"POST", "/spec", payload, true},
		{"GET", "/spec/headers", nil, false},
		{"POST", "/spec/headers", payload[:271], true},
	} {
		var input io.Reader
		if len(test.data) > 0 {
			input = bytes.NewReader(test.data)
			if test.unknownLength {
				// An unknown length selects chunked framing on HTTP/1.1.
				input = io.NopCloser(input)
			}
		}
		request, err := http.NewRequest(test.method, origin+test.path, input)
		check(err)
		request.Header.Add("X-Spec-Probe", "first")
		request.Header.Add("X-Spec-Probe", "second")
		request.Header.Add("X-Empty", "")
		response, err := client.Do(request)
		check(err)
		body, err := io.ReadAll(response.Body)
		response.Body.Close()
		check(err)
		require(response.StatusCode == http.StatusOK && response.ProtoMajor == protocol,
			"unexpected protocol or status on %s %s over HTTP/%d", test.method, test.path, protocol)
		require(len(response.Header.Values("Date")) == 1, "expected one Date field")
		verifyDate(response.Header.Get("Date"))
		contentType := response.Header.Get("Content-Type")
		switch {
		case test.path == "/spec/headers":
			fields := strings.ToLower(strings.ReplaceAll(string(body), "\r\n", "\n"))
			require(contentType == "text/plain" && strings.Contains(fields, "x-spec-probe: first\n") &&
				strings.Contains(fields, "x-spec-probe: second\n") && strings.Contains(fields, "x-empty: \n"),
				"request field echo lost repeated or empty fields")
		case test.method == "HEAD":
			require(contentType == "text/plain" && response.ContentLength == int64(len("spec ok")) && len(body) == 0,
				"incorrect HEAD /spec metadata or body")
		case test.method == "OPTIONS":
			require(response.Header.Get("Allow") == "GET, HEAD, POST, OPTIONS", "incorrect /spec methods")
		case test.method == "GET":
			require(contentType == "text/plain" && string(body) == "spec ok", "incorrect GET /spec")
		case test.method == "POST":
			require(contentType == "application/octet-stream" && bytes.Equal(body, test.data), "incorrect binary /spec echo")
		}
	}
}
