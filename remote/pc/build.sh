#!/bin/sh
# Builds "Galaxy A51.exe" for Windows on Linux: build.sh [output file].
# Needs Go 1.24 and the network, for the modules in go.sum.
set -eu
cd "$(dirname "$0")"
out=${1:-../../build/work/remote/Galaxy A51.exe}
mkdir -p "$(dirname "$out")"
go run github.com/akavel/rsrc@v0.10.2 -arch amd64 -manifest app.manifest -ico app.ico -o rsrc_windows_amd64.syso
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go vet ./...
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -ldflags '-s -w -H windowsgui' -o "$out" .
ls -l "$out"
