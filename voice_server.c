#include "voice_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#pragma comment(lib, "ws2_32.lib")

 static Client       clients[MAX_CLIENTS];
static CRITICAL_SECTION clients_lock;   

 
int64_t read_int64_be(const uint8_t* buf) {
    return ((int64_t)(uint8_t)buf[0] << 56) |
           ((int64_t)(uint8_t)buf[1] << 48) |
           ((int64_t)(uint8_t)buf[2] << 40) |
           ((int64_t)(uint8_t)buf[3] << 32) |
           ((int64_t)(uint8_t)buf[4] << 24) |
           ((int64_t)(uint8_t)buf[5] << 16) |
           ((int64_t)(uint8_t)buf[6] <<  8) |
           ((int64_t)(uint8_t)buf[7]);
}

int32_t read_int32_be(const uint8_t* buf) {
    return ((int32_t)(uint8_t)buf[0] << 24) |
           ((int32_t)(uint8_t)buf[1] << 16) |
           ((int32_t)(uint8_t)buf[2] <<  8) |
           ((int32_t)(uint8_t)buf[3]);
}

 
void uuid_from_msb_lsb(int64_t msb, int64_t lsb, char* out) {
    uint64_t m = (uint64_t)msb;
    uint64_t l = (uint64_t)lsb;

    snprintf(out, UUID_STR_LEN,
        "%08x-%04x-%04x-%04x-%012llx",
        (uint32_t)((m >> 32) & 0xFFFFFFFF),
        (uint32_t)((m >> 16) & 0xFFFF),
        (uint32_t)( m        & 0xFFFF),
        (uint32_t)((l >> 48) & 0xFFFF),
        (unsigned long long)(l & 0x0000FFFFFFFFFFFFULL)
    );
}
 
int decode_packet(const uint8_t* buf, int len, VoicePacket* out) {
    if (len < HEADER_SIZE) return 0;  // too short

    int64_t user_msb = read_int64_be(buf + OFFSET_USER_MSB);
    int64_t user_lsb = read_int64_be(buf + OFFSET_USER_LSB);
    int64_t room_msb = read_int64_be(buf + OFFSET_ROOM_MSB);
    int64_t room_lsb = read_int64_be(buf + OFFSET_ROOM_LSB);

    out->type      = buf[OFFSET_TYPE];
    out->sequence  = read_int32_be(buf + OFFSET_SEQUENCE);
    out->timestamp = read_int64_be(buf + OFFSET_TIMESTAMP);
    out->audioLen  = len - HEADER_SIZE;
    out->audioData = (out->audioLen > 0)
                     ? (uint8_t*)(buf + OFFSET_AUDIO)
                     : NULL;

    uuid_from_msb_lsb(user_msb, user_lsb, out->userId);
    uuid_from_msb_lsb(room_msb, room_lsb, out->roomId);

    return 1;
}

 
int find_client(const char* userId, Client* clients, int maxClients) {
    for (int i = 0; i < maxClients; i++) {
        if (clients[i].active && strcmp(clients[i].userId, userId) == 0)
            return i;
    }
    return -1;
}

int find_free_slot(Client* clients, int maxClients) {
    for (int i = 0; i < maxClients; i++) {
        if (!clients[i].active) return i;
    }
    return -1;
}

void remove_client(const char* userId, Client* clients, int maxClients) {
    for (int i = 0; i < maxClients; i++) {
        if (clients[i].active && strcmp(clients[i].userId, userId) == 0) {
            clients[i].active = 0;
            memset(clients[i].userId, 0, UUID_STR_LEN);
            return;
        }
    }
}

 
void broadcast(SOCKET sock, const uint8_t* data, int len,
               const char* excludeId, Client* clients, int maxClients) {

    EnterCriticalSection(&clients_lock);

    for (int i = 0; i < maxClients; i++) {
        if (!clients[i].active) continue;
        if (strcmp(clients[i].userId, excludeId) == 0) continue;

        int sent = sendto(sock,
                          (const char*)data, len, 0,
                          (struct sockaddr*)&clients[i].addr,
                          sizeof(clients[i].addr));

        if (sent == SOCKET_ERROR) {
            fprintf(stderr, "[Server] sendto failed for %s: %d\n",
                    clients[i].userId, WSAGetLastError());
        }
    }

    LeaveCriticalSection(&clients_lock);
}

 
int main(int argc, char* argv[]) {
    int port = DEFAULT_PORT;
    if (argc > 1) port = atoi(argv[1]);

   
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "[Server] WSAStartup failed: %d\n", WSAGetLastError());
        return 1;
    }

     
    memset(clients, 0, sizeof(clients));
    InitializeCriticalSection(&clients_lock);

    
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        fprintf(stderr, "[Server] socket() failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

 
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port        = htons((u_short)port);

    if (bind(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        fprintf(stderr, "[Server] bind() failed: %d\n", WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    printf("[Server] Voice server started on UDP port %d\n", port);
    printf("[Server] Max clients: %d\n", MAX_CLIENTS);

 
    uint8_t buf[BUFFER_SIZE];

    while (1) {
        struct sockaddr_in sender_addr;
        int sender_len = sizeof(sender_addr);

        int recv_len = recvfrom(sock,
                                (char*)buf, BUFFER_SIZE, 0,
                                (struct sockaddr*)&sender_addr,
                                &sender_len);

        if (recv_len == SOCKET_ERROR) {
            fprintf(stderr, "[Server] recvfrom() error: %d\n", WSAGetLastError());
            continue;
        }

        
        VoicePacket packet;
        if (!decode_packet(buf, recv_len, &packet)) {
            fprintf(stderr, "[Server] Malformed packet (%d bytes) — ignored\n", recv_len);
            continue;
        }

      
        EnterCriticalSection(&clients_lock);

        switch (packet.type) {

            case PACKET_JOIN: {
                int existing = find_client(packet.userId, clients, MAX_CLIENTS);
                if (existing == -1) {
                    int slot = find_free_slot(clients, MAX_CLIENTS);
                    if (slot == -1) {
                        fprintf(stderr, "[Server] Client table full — rejecting %s\n",
                                packet.userId);
                    } else {
                        strncpy(clients[slot].userId, packet.userId, UUID_STR_LEN - 1);
                        clients[slot].addr   = sender_addr;
                        clients[slot].active = 1;
                        printf("[Server] JOIN  | %s | %s:%d\n",
                               packet.userId,
                               inet_ntoa(sender_addr.sin_addr),
                               ntohs(sender_addr.sin_port));
                    }
                }
                LeaveCriticalSection(&clients_lock);
                broadcast(sock, buf, recv_len, packet.userId, clients, MAX_CLIENTS);
                break;
            }

            case PACKET_AUDIO: {
                // Auto-register if not seen yet
                int existing = find_client(packet.userId, clients, MAX_CLIENTS);
                if (existing == -1) {
                    int slot = find_free_slot(clients, MAX_CLIENTS);
                    if (slot != -1) {
                        strncpy(clients[slot].userId, packet.userId, UUID_STR_LEN - 1);
                        clients[slot].addr   = sender_addr;
                        clients[slot].active = 1;
                    }
                }
                LeaveCriticalSection(&clients_lock);
                broadcast(sock, buf, recv_len, packet.userId, clients, MAX_CLIENTS);
                break;
            }

            case PACKET_LEAVE: {0
                printf("[Server] LEAVE | %s | %s:%d\n",
                       packet.userId,
                       inet_ntoa(sender_addr.sin_addr),
                       ntohs(sender_addr.sin_port));
                remove_client(packet.userId, clients, MAX_CLIENTS);
                LeaveCriticalSection(&clients_lock);
                broadcast(sock, buf, recv_len, packet.userId, clients, MAX_CLIENTS);
                break;
            }

            default:
                LeaveCriticalSection(&clients_lock);
                fprintf(stderr, "[Server] Unknown packet type 0x%02x — ignored\n",
                        packet.type);
                break;
        }
    }

    
    DeleteCriticalSection(&clients_lock);
    closesocket(sock);
    WSACleanup();
    return 0;
}