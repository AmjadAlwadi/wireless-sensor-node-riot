#include "bme680.h"
#include "bme680_params.h"

#include "net/gnrc.h"
#include "net/gnrc/netreg.h"
#include "net/gnrc/ipv6.h"
#include "net/gnrc/netif.h"
#include "net/gnrc/netif/hdr.h"
#include "net/gnrc/udp.h"
#include "net/gnrc/pktdump.h"

#include "icc_timestamp.h"
#include "packet_compression.h"

#include <inttypes.h>

#include "udp.h"

#ifdef DEBUG_OWN
  #define debug(msg) printf("%s\n", msg)
#else
  #define debug(msg) ((void)0)
#endif


extern bool ack;
extern bool ready;
extern bool new_data;
extern bool save;

extern gnrc_netif_t *netif_main;
extern gnrc_netif_t *netif_sub;

extern measurement_t received_data[4];

extern struct bme680_field_data bme680_data;

extern uint64_t global_timestamp;
extern uint64_t timestamp_freeze;

uint16_t message_counter = 0;
uint16_t command_counter = 0;
uint16_t last_received_command_id = 0;
uint16_t main_channel = 12;
uint16_t sub_channel = 0;

bool sensor_thread_started = false;


/* Sink (29) <---> Node 2 (34) <---> Node 3 (02) <---> Node 4 (04) */
/* Whitelisted addresses */
#ifdef SINK
    char* sub_addr_right  = "fe80::ec96:abd2:72af:8a01";   /* Node 2 */
    char* main_addr_right = "fe80::ec96:abd2:72af:8a00";   /* Node 2 */
    node_id_t node_id_type = NODE_ID_SINK;
#elif NODE2
    char* sub_addr_left   = "fe80::e8cc:275a:627d:26d7";   /* Sink */
    char* main_addr_left  = "fe80::e8cc:275a:627d:26d6";   /* Sink */
    char* sub_addr_right  = "fe80::6cfb:29e0:e049:a06b";   /* Node 3 */
    char* main_addr_right = "fe80::6cfb:29e0:e049:a06a";   /* Node 3 */
    node_id_t node_id_type = NODE_ID_NODE2;
#elif NODE3
    char* sub_addr_left   = "fe80::ec96:abd2:72af:8a01";   /* Node 2 */
    char* main_addr_left  = "fe80::ec96:abd2:72af:8a00";   /* Node 2 */
    char* sub_addr_right  = "fe80::a45d:c198:d8d9:e82b";   /* Node 4 */
    char* main_addr_right = "fe80::a45d:c198:d8d9:e82a";   /* Node 4 */
    node_id_t node_id_type = NODE_ID_NODE3;
#elif NODE4
    char* sub_addr_left   = "fe80::6cfb:29e0:e049:a06b";   /* Node 3 */
    char* main_addr_left  = "fe80::6cfb:29e0:e049:a06a";   /* Node 3 */
    node_id_t node_id_type = NODE_ID_NODE4;
#endif


extern void start_sensor_thread(void);


bool l3_check_whitelist(ipv6_addr_t sender_addr) {
    ipv6_addr_t sub_addr;
    ipv6_addr_t main_addr;

    char sender[200];
    ipv6_addr_to_str(sender, &sender_addr, sizeof(sender));
    debug(sender);

    /* Check if coming from the left neighbour */
    #if defined(NODE2) || defined(NODE3) || defined(NODE4)
        ipv6_addr_from_str(&sub_addr, sub_addr_left);
        ipv6_addr_from_str(&main_addr, main_addr_left);
        if (!ipv6_addr_equal(&sub_addr, &sender_addr) && !ipv6_addr_equal(&main_addr, &sender_addr)) {
            #if defined(NODE2) || defined(NODE3)
                ipv6_addr_from_str(&sub_addr, sub_addr_right);
                ipv6_addr_from_str(&main_addr, main_addr_right);
                if (!ipv6_addr_equal(&sub_addr, &sender_addr) && !ipv6_addr_equal(&main_addr, &sender_addr)) {
                    return false;
                }
            #elif defined(NODE4)
                return false;
            #endif
        }
    #endif
    #if defined(SINK)
        ipv6_addr_from_str(&sub_addr, sub_addr_right);
        ipv6_addr_from_str(&main_addr, main_addr_right);
        if (!ipv6_addr_equal(&sub_addr, &sender_addr) && !ipv6_addr_equal(&main_addr, &sender_addr)) {
            return false;
        }
    #endif

    return true;
}

void *_fwd_eventloop(void *arg)
{
    (void)arg;

    msg_t msg, msg_q[8];
    gnrc_netreg_entry_t me_reg = GNRC_NETREG_ENTRY_INIT_PID(GNRC_NETREG_DEMUX_CTX_ALL,
                                                            thread_getpid());

    msg_init_queue(msg_q, 8);

    gnrc_netreg_register(GNRC_NETTYPE_SIXLOWPAN, &me_reg);

    while(1) {
        msg_receive(&msg);
        gnrc_pktsnip_t* pkt = msg.content.ptr;

        debug("udp: received message");

        /* Check whitelist: drop message if sender is not a known neighbour */
        gnrc_pktsnip_t* ipv6 = gnrc_pktsnip_search_type(pkt, GNRC_NETTYPE_IPV6);
        ipv6_hdr_t* ipv6_hdr = (ipv6_hdr_t *) ipv6->data;
        if(!l3_check_whitelist(ipv6_hdr->src)) {
            gnrc_pktbuf_release(pkt);
            continue;
        }
        debug("udp: passed whitelist");

        gnrc_pktsnip_t* own_data = NULL;
        gnrc_pktsnip_t* other_payload_snip = gnrc_pktsnip_search_type(pkt, GNRC_NETTYPE_UNDEF);
        measurement_t* data = other_payload_snip->data;

        debug("udp: found payload");

        /* Handle ACK separately — forward it left or mark it received at sink */
        if (data->type == ACK_TYPE) {
            #ifdef SINK
                ack = true;
                gnrc_pktbuf_release(pkt);
                continue;
            #endif
            #if defined(NODE2) || defined(NODE3)
                while (!ready) {
                    xtimer_msleep(500);
                }
                gnrc_pktsnip_t* ACK_snip = gnrc_pktbuf_add(NULL, data, sizeof(data), GNRC_NETTYPE_UNDEF);
                send_left(ACK_snip);
                debug("udp: forwarding ACK");
                gnrc_pktbuf_release(pkt);
                continue;
            #endif
        }

        debug("udp: not ACK");

        bool command_received = data->type != DATA;

        /* If measurement data, prepend our own data before forwarding to sink */
        if (!command_received) {
            debug("udp: measurement received");

            /* Reset counter at max to allow new messages */
            if (message_counter == UINT16_MAX){
                message_counter = 0;
            }

            if(data->message_counter > message_counter) {
                /* Offset by -1 in case a message gets lost, to avoid desyncing data sets */
                message_counter = data->message_counter - 1;
                #ifndef SINK
                    own_data = create_single_measurement_snip(data);
                #endif
            } else {
                gnrc_pktbuf_release(pkt);
                debug("udp: dropped message with same message id");
                continue;
            }

        } else {
            own_data = gnrc_pktbuf_add(NULL, data, sizeof(data), GNRC_NETTYPE_UNDEF);
            debug("udp: command received");
        }

        /* Forwarding */
        #if defined(NODE2) || defined(NODE3)
            if (command_received && last_received_command_id != data->message_counter){
                send_right(own_data);
                debug("udp: forwarding command");
            } else {
                send_left(own_data);
                debug("udp: forwarding measurement");
            }
        #endif

        #ifdef SINK
            /* Pass received measurement data to main thread */
            while(new_data) {
                xtimer_msleep(50);
            }
            new_data = true;
            measurement_t measurement_data = create_single_measurement();
            for (int i = 0; i < 3; i++) {
                memcpy(&received_data[i], &data[i], sizeof(measurement_t));
            }
            memcpy(received_data + 3, &measurement_data, sizeof(measurement_t));
            save = true;
        #endif

        #if defined(NODE2) || defined(NODE3) || defined(NODE4)
            if (last_received_command_id != data->message_counter){
                last_received_command_id = data->message_counter;

                if ((data->type == START_MEASUREMENT)) {
                    LED0_ON;
                    if (!sensor_thread_started){
                        global_timestamp = data->timestamp;
                        start_sensor_thread();
                        sensor_thread_started = true;
                        debug("udp: starting sensor thread");
                    }
                }
            }
        #endif

        #ifdef NODE4
            if ((data->type == START_MEASUREMENT)) {
                ready = false;
            }
        #endif

        (void)own_data;
        debug("udp: loop ended an iteration");
        gnrc_pktbuf_release(pkt);
    }
    /* never reached */
    return NULL;
}


void udp_send(char* addr, gnrc_pktsnip_t* payload, gnrc_netif_t* iface) {
    ipv6_addr_t dest_addr;

    if (ipv6_addr_from_str(&dest_addr, addr) == NULL) {
        puts("ERROR: ipv6 addr");
        return;
    }

    gnrc_pktsnip_t *udp, *ip;

    udp = gnrc_udp_hdr_build(payload, 1234, 1234);
    if (!udp) {
        puts("ERROR: Failed to build UDP header");
        gnrc_pktbuf_release(payload);
        return;
    }

    ip = gnrc_ipv6_hdr_build(udp, NULL, &dest_addr);
    if (!ip) {
        puts("ERROR: Failed to build IPv6 header");
        gnrc_pktbuf_release(udp);
        return;
    }

    /* add netif header, set process-id of network interface */
    gnrc_pktsnip_t *netif = gnrc_netif_hdr_build(NULL, 0, NULL, 0);
    if (!netif) {
        puts("ERROR: Failed to build netif header");
        gnrc_pktbuf_release(ip);
        return;
    }

    ((gnrc_netif_hdr_t *)netif->data)->if_pid = iface->pid;

    /* prepend ip packet with netif header */
    LL_PREPEND(ip, netif);

    /* dispatch packet through network stack = send */
    int res = gnrc_netapi_dispatch_send(GNRC_NETTYPE_UDP, GNRC_NETREG_DEMUX_CTX_ALL, ip);

    if (res < 0) {
        puts("ERROR: Failed to send packet");
        gnrc_pktbuf_release(ip);
    } else {
        printf("Send message to: %s,   %d\n", addr, res);
    }
}


#if defined(NODE2) || defined(NODE3) || defined(NODE4)
void send_left(gnrc_pktsnip_t* payload){
    gnrc_pktsnip_t *payload_copy = gnrc_pktbuf_add(NULL, payload->data, payload->size, payload->type);

    udp_send(main_addr_left, payload, netif_main);
    debug("udp: send over main ghz");
    udp_send(sub_addr_left, payload_copy, netif_sub);
    debug("udp: send over sub ghz");
}
#endif


#if defined(SINK) || defined(NODE2) || defined(NODE3)
void send_right(gnrc_pktsnip_t* payload){
    gnrc_pktsnip_t *payload_copy = gnrc_pktbuf_add(NULL, payload->data, payload->size, payload->type);

    udp_send(main_addr_right, payload, netif_main);
    debug("udp: send over main ghz");
    udp_send(sub_addr_right, payload_copy, netif_sub);
    debug("udp: send over sub ghz");
}
#endif


/* Reads measurement data, formats it as a packet snip for forwarding */
gnrc_pktsnip_t* create_single_measurement_snip(void* data) {
    measurement_t measurement_data = create_single_measurement();

    #ifndef NODE4
        int amount_received = 1; /* Implies Node3 */
        #ifdef SINK
        amount_received = 3;
        #elif NODE2
        amount_received = 2;
        #endif

        measurement_t *received_measurements = (measurement_t *)data;

        /* New buffer to hold received measurements and own measurement */
        uint8_t send_buffer[(amount_received + 1) * sizeof(measurement_t)];

        /* Copy received measurements into buffer */
        memcpy(send_buffer, received_measurements, amount_received * sizeof(measurement_t));

        /* Append own measurement */
        memcpy(
            send_buffer + (amount_received * sizeof(measurement_t)),
            &measurement_data,
            sizeof(measurement_t)
        );

        return gnrc_pktbuf_add(NULL, send_buffer, sizeof(send_buffer), GNRC_NETTYPE_UNDEF);

    #else
        (void) data;
        return gnrc_pktbuf_add(NULL, &measurement_data, sizeof(measurement_data), GNRC_NETTYPE_UNDEF);
    #endif
}


/* Returns a current measurement struct */
measurement_t create_single_measurement(void) {
    struct bme680_field_data deep_copy;
    memcpy(&deep_copy, &bme680_data, sizeof(bme680_data));

    /* Reset counter at max to allow message_counter to increment again */
    if (message_counter == UINT16_MAX){
        message_counter = 0;
    }

    measurement_t measurement_data = {
        .node_id = node_id_type,
        .message_counter = ++message_counter,
        .temperature = compress_temp(deep_copy.temperature),
        .pressure = compress_pressure(deep_copy.pressure),
        .timestamp = timestamp_freeze,
        .type = DATA
    };

    return measurement_data;
}


#ifdef NODE4
    void send_single_measurement(void){
        gnrc_pktsnip_t* payload = create_single_measurement_snip(NULL);
        send_left(payload);
    }
#endif


#ifdef SINK
    void send_start_measurement_command(void){
        uint64_t timestamp = 0;
        icc_timestamp_get(&timestamp);
        global_timestamp = timestamp + 2000000; /* Two second offset */
        measurement_t command = {
            .type = START_MEASUREMENT,
            .message_counter = ++command_counter,
            .timestamp = global_timestamp
        };
        gnrc_pktsnip_t* command_payload = gnrc_pktbuf_add(NULL, &command, sizeof(command), GNRC_NETTYPE_UNDEF);
        send_right(command_payload);
    }
#endif
