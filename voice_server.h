#ifndef VOICE_SERVER_H
#define VOICE_SERVER_H

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>
 
#define DEFAULT_PORT        4000
#define BUFFER_SIZE         4096
#define MAX_CLIENTS         64
#define UUID_STR_LEN        37     

 
#define PACKET_AUDIO        0x00
#define PACKET_JOIN         0x01
#define PACKET_LEAVE        0x02

// ── Wire format offsets ──────────────────────────────────────────────
// [1]  type        byte
// [8]  userId MSB  int64 big-endian
// [8]  userId LSB  int64 big-endian
// [8]  roomId MSB  int64 big-endian
// [8]  roomId LSB  int64 big-endian
// [4]  sequence    int32 big-endian
// [8]  timestamp   int64 big-endian
// [*]  audioData   remaining bytes
#define OFFSET_TYPE         0
#define OFFSET_USER_MSB     1
#define OFFSET_USER_LSB     9
#define OFFSET_ROOM_MSB     17
#define OFFSET_ROOM_LSB     25
#define OFFSET_SEQUENCE     33
#define OFFSET_TIMESTAMP    37
#define OFFSET_AUDIO        45
#define HEADER_SIZE         45
 

typedef struct {
    char              userId[UUID_STR_LEN];   
    struct sockaddr_in addr;                   
    int               active;                 // 1 = in use, 0 = free slot
} Client;


typedef struct {
    uint8_t  type;
    char     userId[UUID_STR_LEN];
    char     roomId[UUID_STR_LEN];
    int32_t  sequence;
    int64_t  timestamp;
    uint8_t* audioData;
    int      audioLen;
} VoicePacket;

 
int     decode_packet(const uint8_t* buf, int len, VoicePacket* out);
void    uuid_from_msb_lsb(int64_t msb, int64_t lsb, char* out);
int64_t read_int64_be(const uint8_t* buf);
int32_t read_int32_be(const uint8_t* buf);
void    broadcast(SOCKET sock, const uint8_t* data, int len,
                  const char* excludeId, Client* clients, int maxClients);
int     find_client(const char* userId, Client* clients, int maxClients);
int     find_free_slot(Client* clients, int maxClients);
void    remove_client(const char* userId, Client* clients, int maxClients);

#endif 