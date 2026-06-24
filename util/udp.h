#ifndef _UDP_H_
#define _UDP_H_

#include "net/gnrc.h"
#include "net/gnrc/netreg.h"
#include "net/gnrc/netif.h"
#include "net/gnrc/netif/hdr.h"
#include "net/gnrc/udp.h"
#include "net/gnrc/ipv6.h"

#include "msg.h"

#include <stdio.h>

/* Resolution mode: controls bit-width of temperature and pressure fields */
// 17-bit total
#if defined(RES_MODE_3)
  #define TEMP_RESOLUTION 7
  #define PRESS_RESOLUTION 10
  #define MULTIPLIER 100

// 24-bit total
#elif defined(RES_MODE_2)
  #define TEMP_RESOLUTION 11
  #define PRESS_RESOLUTION 13
  #define MULTIPLIER 10

// 31-bit total (default)
#else
  #define TEMP_RESOLUTION 14
  #define PRESS_RESOLUTION 17
  #define MULTIPLIER 1
#endif


/* 2-bit message type field */
typedef enum {
    DATA              = 0,
    START_MEASUREMENT = 1,
    SWITCH_CHANNEL    = 2,
    ACK_TYPE          = 3,
} measurement_type_t;

/* 2-bit node ID field */
typedef enum {
    NODE_ID_SINK  = 0,
    NODE_ID_NODE2 = 1,
    NODE_ID_NODE3 = 2,
    NODE_ID_NODE4 = 3
} node_id_t;


/*
 * Packed measurement struct.
 * Size scales with resolution: min 13 bytes, max 15 bytes.
 */
typedef struct __attribute__((__packed__)){
    measurement_type_t  type : 5;
    node_id_t node_id : 2;
    uint16_t message_counter;
    uint16_t  temperature : TEMP_RESOLUTION;
    uint32_t pressure : PRESS_RESOLUTION;
    uint64_t timestamp;
} measurement_t;


bool l3_check_whitelist(ipv6_addr_t sender_addr);
void *_fwd_eventloop(void *arg);
void udp_send(char* addr, gnrc_pktsnip_t* payload, gnrc_netif_t* iface);

#if defined(NODE2) || defined(NODE3) || defined(NODE4)
void send_left(gnrc_pktsnip_t* payload);
#endif

#if defined(SINK) || defined(NODE2) || defined(NODE3)
void send_right(gnrc_pktsnip_t* payload);
#endif

gnrc_pktsnip_t* create_single_measurement_snip(void* data);
measurement_t create_single_measurement(void);
bool parse_measurement_payload(const gnrc_pktsnip_t* pkt, measurement_t* out_data);

#ifdef NODE4
    void send_single_measurement(void);
#endif

#ifdef SINK
    void send_start_measurement_command(void);
#endif


#endif /* _UDP_H_ */
