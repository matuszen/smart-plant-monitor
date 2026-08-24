#!/usr/bin/env bash
set -euo pipefail

port=""
test_link=false

usage() {
    echo "Usage: $0 [--port /dev/ttyUSB0] [--test-link]"
}

while (($# > 0)); do
    case "$1" in
        --port)
            [[ $# -ge 2 ]] || { usage; exit 2; }
            port="$2"
            shift 2
            ;;
        --test-link)
            test_link=true
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            usage
            exit 2
            ;;
    esac
done

if [[ -z "$port" ]]; then
    mapfile -t ports < <(compgen -G '/dev/ttyUSB*' || true)
    if ((${#ports[@]} != 1)); then
        echo "Could not select exactly one USB serial port."
        echo "Pass it explicitly, for example: --port /dev/ttyUSB0"
        exit 1
    fi
    port="${ports[0]}"
fi

if [[ ! -e "$port" ]]; then
    echo "Serial port does not exist: $port"
    exit 1
fi

if [[ ! -r "$port" || ! -w "$port" ]]; then
    echo "No permission to use $port. Add your user to the dialout group or run this script with sudo."
    exit 1
fi

configure_port() {
    stty -F "$port" 9600 raw cs8 -cstopb -parenb -ixon -ixoff -crtscts min 1 time 0
}

to_hex() {
    od -An -tx1 -v "$1" | tr -s '[:space:]' ' ' | sed 's/^ //; s/ $//' | tr '[:lower:]' '[:upper:]'
}

response_file="$(mktemp)"
payload_file="$(mktemp)"
trap 'rm -f "$response_file" "$payload_file"' EXIT

echo "Selected E22 port: $port"
echo "Switch the E22 to configuration mode: hold its button for more than 1.5 seconds and release it."
read -r -p "Press Enter when the LED is solid red"

configure_port
exec 3<>"$port"

printf '\xC1\x00\x07' >&3
echo "TX: C1 00 07"
timeout 3 head -c 10 <&3 >"$response_file" || true

exec 3>&-
exec 3<&-

received_size="$(wc -c <"$response_file")"
received_hex="$(to_hex "$response_file")"
expected_hex="C1 00 07 00 00 00 62 00 17 03"

echo "RX: $received_hex"
if [[ "$received_size" -ne 10 || "$received_hex" != "$expected_hex" ]]; then
    echo "E22 settings are not compatible."
    echo "Expected: $expected_hex"
    exit 1
fi

echo "E22 settings verified: 433.125 MHz, NETID 0, 9600 8N1, 2.4 kbps, transparent mode, 22 dBm."

if [[ "$test_link" != true ]]; then
    echo "Switch the LED back to green and open $port at 9600 8N1."
    exit 0
fi

echo "Switch the E22 back to transmission mode: hold its button for more than 1.5 seconds and release it."
read -r -p "Press Enter when the LED is solid green"

configure_port
exec 3<>"$port"

message="PING from Linux $(date +%H:%M:%S)"
printf '%s\r\n' "$message" >&3
echo "Sending: $message"
echo "Listening for 15 seconds..."

timeout 15 cat <&3 >"$payload_file" || true

exec 3>&-
exec 3<&-

if [[ -s "$payload_file" ]]; then
    cat "$payload_file"
else
    echo "WARNING: No radio data was received."
fi
