#!/usr/bin/env bash
# Run one HTTP Arena profile against a server listening on the standard ports.
set -euo pipefail

if [[ $# != 3 ]]; then
    echo "Usage: $0 HTTP_ARENA_DIRECTORY PROFILE CONNECTIONS" >&2
    exit 2
fi

library="$1/scripts/lib"
profile=$2
connections=$3
source "$library/common.sh"
source "$library/profiles.sh"
case "$profile" in
    baseline-h2|baseline-h2c|json-h2c|static-h2|baseline-h3|static-h3) ;;
    unary-grpc|unary-grpc-tls|echo-ws|echo-ws-pipeline|echo-ws-limited) ;;
    baseline|limited-conn|async|json|json-tls|json-comp|static-tls) ;;
    latency-10k|latency-1m|8gbit|connections-1m|uneven-con) ;;
    *) fail "Unsupported profile $profile" ;;
esac
parse_profile "${PROFILES[$profile]}"
[[ "$connections" =~ ^[1-9][0-9]*$ ]] || fail "Expected a positive connection count"
[[ ",$PROF_CONNS," == *",$connections,"* ]] || fail "$profile accepts $PROF_CONNS connections"
tool=$(endpoint_tool "$PROF_ENDPOINT")
source "$library/tools/$tool.sh"
tool=${tool//-/_}
if [[ "$tool" == h2load ]]; then
    h2load_check_version
fi
if [[ "$tool" == zrk || "$profile" == connections-1m || "$profile" == uneven-con ]]; then
    [[ -r "${SERVER_CPU_STAT:-}" ]] || fail "Set SERVER_CPU_STAT to the server cgroup v2 cpu.stat file"
fi
if [[ "$tool" == zrk || "$profile" == connections-1m ]]; then
    samples=$(mktemp -d)
    trap 'rm -f -- "$samples"/*.kv "$samples"/*.meta "$samples"/echo.bin "$samples"/input.bin "$samples"/reply.bin; rmdir "$samples"' EXIT
    ZRK_ECHO_BODY_FILE="$samples/echo.bin"
fi
if [[ "$profile" == connections-1m || "$profile" == uneven-con ]]; then
    # The gcannon window monitors read CPU time from the server's cgroup.
    CONTAINER_NAME=$(dirname "$SERVER_CPU_STAT")
    _cgroup_cpu_path() {
        printf '%s/cpu.stat' "$1"
    }
fi
if [[ "$profile" == connections-1m ]]; then
    # A single ramp already repeats the last step.
    RUNS=${CONN_RAMP_RUNS:-1}
elif [[ "$profile" == uneven-con ]]; then
    # The client identifies the busy server CPUs from the loopback replies.
    PROF_CPU=$(cat "$CONTAINER_NAME/cpuset.cpus.effective")
fi

server_cpu_time() {
    awk '$1 == "usage_usec" { print $2; found=1 } END { exit !found }' "$SERVER_CPU_STAT"
}

# Check the negotiated protocol and the computed sum outside the timed interval.
check_sum() {
    local left=$1 right=$2 url protocol result
    if [[ "$profile" == baseline-h2 ]]; then
        url="https://localhost:$H2PORT"
        protocol=--http2
    else
        url="http://localhost:$H2C_PORT"
        protocol=--http2-prior-knowledge
    fi
    result=$(curl --fail --silent --show-error --max-time 10 "$protocol" \
        --write-out ' %{http_version} %{http_code} %{content_type}' \
        "$url/baseline2?a=$left&b=$right")
    [[ "$result" == "$((left + right)) 2 200 text/plain" || "$result" == "$((left + right)) 2 200 text/plain;"* ]] ||
        fail "Unexpected HTTP/2 sum, version, status or media type: $result"
}

check_grpc() (
    local url protocol result temporary
    if [[ "$profile" == unary-grpc-tls ]]; then
        url="https://localhost:$H2PORT"
        protocol=--http2
    else
        url="http://localhost:$PORT"
        protocol=--http2-prior-knowledge
    fi
    temporary=$(mktemp -d)
    trap 'rm -f -- "$temporary"/headers "$temporary"/reply; rmdir "$temporary"' EXIT
    # Reading to END_STREAM lets curl report trailers after a length-delimited body.
    result=$(curl --fail --silent --show-error --max-time 10 "$protocol" --ignore-content-length \
        -H 'content-type: application/grpc' -H 'te: trailers' \
        --data-binary "@$REQUESTS_DIR/grpc-sum.bin" --dump-header "$temporary/headers" \
        --output "$temporary/reply" --write-out '%{http_version} %{http_code} %{content_type}' \
        "$url/benchmark.BenchmarkService/GetSum")
    [[ "$result" == "2 200 application/grpc" || "$result" == "2 200 application/grpc+proto" ]] ||
        fail "Unexpected gRPC version, status or media type: $result"
    grep -Eiq '^grpc-status:[[:space:]]*0[[:space:]]*$' "$temporary/headers" ||
        fail "Missing or unsuccessful gRPC status"
    # Arena's SumRequest contains a=1 and b=2. The response carries one uncompressed SumReply.
    printf '\000\000\000\000\002\010\003' | cmp -s - "$temporary/reply" || fail "Incorrect gRPC sum"
)

check_json() {
    local count=$1 factor=$2 url protocol actual encoding
    if [[ "$profile" == json-h2c ]]; then
        url="http://localhost:$H2C_PORT"
        protocol=--http2-prior-knowledge
    elif [[ "$profile" == json-comp ]]; then
        url="http://localhost:$PORT"
        protocol=--http1.1
    else
        url="https://localhost:$H1TLS_PORT"
        protocol=--http1.1
    fi
    if [[ "$profile" == json-comp ]]; then
        actual=$(curl --fail --silent --show-error --max-time 10 "$protocol" --compressed \
            -H "Accept-Encoding: gzip, br" --write-out '\n%header{content-encoding}' "$url/json/$count?m=$factor")
        encoding=${actual##*$'\n'}
        [[ "$encoding" == gzip || "$encoding" == br ]] || fail "Expected gzip or br content encoding"
        actual=${actual%$'\n'*}
    else
        actual=$(curl --fail --silent --show-error --max-time 10 "$protocol" "$url/json/$count?m=$factor")
    fi
    python3 -c '
import json, sys
path, count, factor = sys.argv[1:]
with open(path) as stream:
    items = json.load(stream)[:int(count)]
for item in items:
    item["total"] = item["price"] * item["quantity"] * int(factor)
if json.load(sys.stdin) != {"count": int(count), "items": items}:
    sys.exit("JSON response differs from the dataset or request multiplier")
' "$DATA_DIR/dataset.json" "$count" "$factor" <<< "$actual"
}

# Check each address used by the ramp and reuse the same sockets after one request interval.
check_held_connections() {
    python3 - "$PORT" "$CONN1M_ADDRS" "$connections" "$GCANNON_RATE_CONNECTIONS_1M" <<'PY'
import http.client
import sys
import time
from contextlib import ExitStack, closing

port, addresses, ceiling, rate = map(int, sys.argv[1:])
with ExitStack() as stack:
    clients = []
    for index in range(1, addresses + 1):
        address = f"127.0.0.{index}"
        client = stack.enter_context(closing(http.client.HTTPConnection(address, port, timeout=10)))
        client.connect()
        clients.append((client, client.sock))
    for round_index, (left, right) in enumerate(((13, 42), (1, 2))):
        if round_index:
            time.sleep(ceiling / rate)
        for client, original in clients:
            client.request("GET", f"/baseline11?a={left}&b={right}")
            response = client.getresponse()
            if response.status != 200 or response.read() != str(left + right).encode():
                sys.exit(f"Incorrect held-connection response on {client.host}")
            if client.sock is not original:
                sys.exit(f"Server closed the held connection on {client.host}")
print(f"Verified HTTP/1.1 connection reuse on {addresses} loopback addresses")
PY
}

# The timed zrk payload is constant. Exercise the echo endpoint with independent binary input.
check_tls_echo() {
    local input=$1 result
    shift
    result=$(curl --fail --silent --show-error --max-time 30 --http1.1 --tlsv1.3 \
        -H 'Content-Type: application/octet-stream' "$@" --data-binary "@$input" \
        --output "$samples/reply.bin" --write-out '%{http_version} %{http_code}' \
        "https://localhost:$H1TLS_PORT/echo")
    [[ "$result" == "1.1 200" ]] || fail "Unexpected echo protocol or status: $result"
    cmp -s "$input" "$samples/reply.bin" || fail "TLS echo differs from the submitted bytes"
}

case "$profile" in
    8gbit)
        for size in 0 1 1024 10240 102400; do
            head -c "$size" /dev/urandom > "$samples/input.bin"
            check_tls_echo "$samples/input.bin"
        done
        for size in 10240 102400; do
            head -c "$size" /dev/urandom > "$samples/input.bin"
            check_tls_echo "$samples/input.bin" -H 'Transfer-Encoding: chunked'
        done
        echo "Verified TLS 1.3 binary echoes with Content-Length and chunked framing"
        ;;
    unary-grpc|unary-grpc-tls)
        check_grpc
        ;;
    echo-ws|echo-ws-pipeline|echo-ws-limited)
        python3 "$SCRIPT_DIR/validate-ws.py" localhost "$PORT" /ws || fail "WebSocket validation failed"
        ;;
    baseline-h2|baseline-h2c)
        check_sum 13 42
        check_sum "$((100 + RANDOM % 900))" "$((100 + RANDOM % 900))"
        ;;
    baseline-h3|static-h3)
        # Arena checks four responses on one QUIC connection before timing.
        url="https://localhost:$H2PORT/baseline2?a=13&b=42"
        if [[ "$profile" == static-h3 ]]; then
            url="https://localhost:$H2PORT/static/reset.css"
        fi
        mapfile -t probe < <(_h2load_h3_cmd)
        output=$(h2load_h3_run "${probe[@]}" --alpn-list=h3 -n 4 -c 1 -t 1 "$url") ||
            fail "HTTP/3 probe failed"
        metrics=$(h2load_h3_parse "$PROF_ENDPOINT" "$output") || fail "Invalid HTTP/3 probe"
        grep -qx 'status_2xx=4' <<< "$metrics" || fail "Expected four successful HTTP/3 responses"
        ;;
    static-h2|static-tls)
        protocol=--http2
        while IFS= read -r url; do
            if [[ "$profile" == static-tls ]]; then
                protocol=--http1.1
                url="https://localhost:$H1TLS_PORT/static/${url##*/}"
            fi
            curl --fail --silent --show-error --max-time 10 "$protocol" --compressed \
                -H 'Accept-Encoding: br;q=1, gzip;q=0.8' "$url" |
                cmp - "$DATA_DIR/static/${url##*/}" || fail "Static resource differs from disk: $url"
        done < "$REQUESTS_DIR/static-h2-uris.txt"
        ;;
    json)
        python3 "$SCRIPT_DIR/validate-json.py" localhost "$PORT"
        ;;
    json-h2c|json-tls)
        check_json 50 6
        check_json "$((1 + RANDOM % 50))" "$((2 + RANDOM % 96))"
        ;;
    json-comp)
        check_json 50 6
        check_json 25 "$((2 + RANDOM % 96))"
        ;;
    baseline|limited-conn|latency-10k|latency-1m|connections-1m|uneven-con)
        url="http://localhost:$PORT/baseline11?a=13&b=42"
        [[ "$(curl -fsS --max-time 10 "$url")" == 55 ]] || fail "Incorrect GET sum"
        [[ "$(curl -fsS --max-time 10 -d 20 "$url")" == 75 ]] || fail "Incorrect POST sum"
        [[ "$(curl -fsS --max-time 10 -H 'Transfer-Encoding: chunked' -d 20 "$url")" == 75 ]] ||
            fail "Incorrect chunked POST sum"
        if [[ "$profile" == connections-1m ]]; then
            check_held_connections
        fi
        ;;
    async)
        [[ "$(curl -fsS --max-time 10 "http://localhost:$PORT/delay/17")" == 17 ]] || fail "Incorrect delay response"
        ;;
esac

arguments=$("${tool}_build_args" "$PROF_ENDPOINT" "$connections" "$PROF_PIPELINE" \
    "${PROFILE_DURATION[$profile]:-$DURATION}" "$PROF_REQ")
mapfile -t command_line <<< "$arguments"
if [[ "$profile" == 8gbit ]]; then
    check_tls_echo "$ZRK_ECHO_BODY_FILE"
fi
printf 'Load command'
if [[ "$tool" == gcannon ]]; then
    printf ' %q' "$GCANNON"
fi
printf ' %q' "${command_line[@]}"
printf '\n'
cooldown "$COOLDOWN_TEST" "before $profile at $connections connections"
warmups=${PROFILE_WARMUP[$profile]:-0}
for ((round = 1; round <= warmups; round++)); do
    echo "[warm-up $round/$warmups]"
    output=$("${tool}_run" "${command_line[@]}") || fail "Warm-up failed"
    "${tool}_parse" "$PROF_ENDPOINT" "$output" >/dev/null || fail "Invalid warm-up"
    cooldown "$COOLDOWN_RUN" "after warm-up"
done
best=0
valid=0
for ((run = 1; run <= RUNS; run++)); do
    if ((run > 1)); then
        cooldown "$COOLDOWN_RUN" "between runs"
    fi
    echo "[run $run/$RUNS]"
    if [[ "$tool" == zrk ]]; then
        start=$(server_cpu_time)
    fi
    if ! output=$("${tool}_run" "${command_line[@]}"); then
        warn "Load generator failed: $output"
        continue
    fi
    if [[ "$tool" == zrk ]]; then
        elapsed=$(($(server_cpu_time) - start))
    fi
    echo "$output"
    if ! metrics=$("${tool}_parse" "$PROF_ENDPOINT" "$output"); then
        warn "Invalid measurement"
        continue
    fi
    if [[ "$tool" == wrk && ("$output" == *"Socket errors:"* || "$output" == *"Non-2xx or 3xx responses:"*) ]]; then
        warn "wrk reported errors"
        continue
    fi
    if grep -Eq '^status_[345]xx=[1-9]' <<< "$metrics"; then
        warn "HTTP errors in run $run"
        grep -E '^status_[345]xx=' <<< "$metrics" >&2
        # gcannon computes throughput from successful responses.
        if [[ "$tool" != gcannon ]]; then
            continue
        fi
    fi
    rate=$(awk -F= '$1 == "rps" {print $2}' <<< "$metrics")
    [[ "$rate" =~ ^[1-9][0-9]*$ ]] || continue
    if [[ "$profile" == connections-1m ]]; then
        elapsed=$(awk -F= '$1 == "cpu_usec_window" {print $2}' <<< "$metrics")
        memory=$(awk -F= '$1 == "server_mem_mib" {print $2}' <<< "$metrics")
        [[ "$elapsed" =~ ^[0-9]+$ && "$memory" =~ ^[0-9]+([.][0-9]+)?$ ]] ||
            fail "The held-connection window requires server CPU and memory data"
        echo "stats_mem=${memory}MiB" > "$samples/$run.meta"
    elif [[ "$profile" == uneven-con ]]; then
        echo "$metrics"
    fi
    valid=$((valid + 1))
    echo "run=$run requests_per_second=$rate"
    if [[ "$tool" == zrk || "$profile" == connections-1m ]]; then
        echo "$metrics" > "$samples/$run.kv"
        echo "cpu_usec=$elapsed" >> "$samples/$run.meta"
        echo "$metrics"
        echo "cpu_usec=$elapsed"
    elif ((rate > best)); then
        best=$rate
    fi
done
((valid > 0)) || fail "No valid measurements"
if [[ "$tool" == zrk || "$profile" == connections-1m ]]; then
    winner=$(python3 "$SCRIPT_DIR/latency_score.py" --pick "$samples" --profile "$PROF_ENDPOINT")
    [[ "$winner" =~ ^[1-9][0-9]*$ ]] || fail "No valid fixed-rate score"
    echo "profile=$profile connections=$connections valid=$valid runs=$RUNS selected_run=$winner"
    exit 0
fi
echo "profile=$profile connections=$connections valid=$valid runs=$RUNS best_requests_per_second=$best"
