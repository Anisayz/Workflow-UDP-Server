# Workflow UDP Voice Server

> A lightweight UDP voice relay server written in C, designed to power the real-time voice chat feature of the [WorkFlow](https://github.com/Anisayz/WorkFlow) JavaFX application.

## Overview

This server acts as a voice relay: clients send audio packets over UDP and the server broadcasts them to all other connected clients in the same room. It is stateless by design — each packet carries full identity information (user ID, room ID, sequence, timestamp) so no session state needs to be maintained between packets.

The server supports up to **64 simultaneous clients** and handles three packet types: joining a room, sending audio, and leaving.

## Packet Protocol

Each UDP packet starts with a fixed **45-byte header**, followed by raw audio data:

| Offset | Size | Field |
|--------|------|-------|
| 0 | 1 byte | Packet type (`JOIN=0x01`, `AUDIO=0x00`, `LEAVE=0x02`) |
| 1 | 8 bytes | User ID MSB (big-endian int64) |
| 9 | 8 bytes | User ID LSB (big-endian int64) |
| 17 | 8 bytes | Room ID MSB (big-endian int64) |
| 25 | 8 bytes | Room ID LSB (big-endian int64) |
| 33 | 4 bytes | Sequence number (big-endian int32) |
| 37 | 8 bytes | Timestamp (big-endian int64) |
| 45 | N bytes | Audio data (raw PCM or encoded) |

User and room IDs are transmitted as two int64 values (MSB + LSB) and decoded server-side into standard UUID strings.

## Behavior

- **JOIN**: registers the client and broadcasts the join packet to all other connected clients.
- **AUDIO**: auto-registers the client if not already known, then broadcasts the audio to all other clients in the pool.
- **LEAVE**: removes the client from the table and notifies the others.
- Malformed packets (shorter than the 45-byte header) are silently dropped.

## Project Structure

```
.
├── voice_server.h   # Constants, structs (Client, VoicePacket), function declarations
└── voice_server.c   # Server implementation: main loop, packet decoding, broadcast logic
```

## Requirements

- Windows (uses Winsock2 / `ws2_32.lib`)
- C compiler: MSVC, MinGW, or clang-cl

## Build

### MinGW / MSYS2

```bash
gcc -O2 -o voice_server.exe voice_server.c -lws2_32
```

### MSVC (Developer Command Prompt)

```bash
cl voice_server.c ws2_32.lib /Fe:voice_server.exe
```

## Usage

```bash
# Start on the default port (4000)
voice_server.exe

# Start on a custom port
voice_server.exe 5000
```

The server prints a log line for every JOIN and LEAVE event and reports errors to stderr.

## Configuration

Key constants defined in `voice_server.h`:

| Constant | Default | Description |
|---|---|---|
| `DEFAULT_PORT` | `4000` | UDP port the server listens on |
| `BUFFER_SIZE` | `4096` | Maximum packet size in bytes |
| `MAX_CLIENTS` | `64` | Maximum simultaneous connections |

## Related

- **[WorkFlow](https://github.com/Anisayz/WorkFlow)** — the JavaFX desktop application that connects to this server for voice communication.
