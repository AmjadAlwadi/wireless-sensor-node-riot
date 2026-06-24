#include <stdio.h>

#include "board.h"
#include "ztimer.h"
#include "periph/gpio.h"

#include "net/gnrc.h"
#include "net/gnrc/netreg.h"
#include "net/gnrc/ipv6.h"
#include "net/gnrc/netif.h"
#include "net/gnrc/netif/hdr.h"
#include "net/gnrc/udp.h"

#include "bme680.h"
#include "bme680_params.h"

#include "util/packet_compression.h"


#define PORT 8234
#define DEST_ADDR "fe80::ec96:abd2:72af:8a00"
#define MAIN_QUEUE_SIZE 1024

bme680_t bme680;
struct bme680_field_data bme680_data;


int init_bme(bme680_t *b) {
    BME688_ON;
    xtimer_msleep(10);

    if (bme680_init(b, bme680_params) != BME680_OK) {
        printf("Could not initialize BME688\n");
        return -1;
    }
    return 0;
}


static void parse_ipv6(ipv6_addr_t *dest_addr){
    if (ipv6_addr_from_str(dest_addr, DEST_ADDR) == NULL) {
        puts("Error: unable to parse destination address");
    }
}


static void send(ipv6_addr_t* addr, int port) {
    gnrc_pktsnip_t *payload, *udp, *ip;

    uint16_t ct = compress_temp(bme680_data.temperature);

    /* allocate payload, udp-header, ip-header */
    payload = gnrc_pktbuf_add(NULL, &ct, sizeof(ct), GNRC_NETTYPE_UNDEF);
    udp = gnrc_udp_hdr_build(payload, port, port);
    ip = gnrc_ipv6_hdr_build(udp, NULL, addr);

    /* add netif header, set process-id of network interface */
    gnrc_pktsnip_t *netif = gnrc_netif_hdr_build(NULL, 0, NULL, 0);
    ((gnrc_netif_hdr_t *)netif->data)->if_pid = (kernel_pid_t) gnrc_netif_iter(NULL)->pid;

    /* prepend ip packet with netif header */
    LL_PREPEND(ip, netif);

    /* dispatch packet through network stack = send */
    gnrc_netapi_dispatch_send(GNRC_NETTYPE_UDP, GNRC_NETREG_DEMUX_CTX_ALL, ip);
}


__attribute__((used))
static void on_button_pressed(void* args){
    (void) args;
    ipv6_addr_t dest_addr;
    parse_ipv6(&dest_addr);
    send(&dest_addr, PORT);
    puts("Sent message\n");
    LED3_TOGGLE;
}


static void _handle_incoming_pkt(gnrc_pktsnip_t* packet){
    (void) packet;
    puts("Received a message");
    gnrc_pktsnip_t* payload_snip =
    gnrc_pktsnip_search_type(packet, GNRC_NETTYPE_UNDEF);

    int16_t temp = *(int16_t*)payload_snip->data;

    /* output and free */
    printf("Remote temp: %d\n", temp);

    gnrc_pktbuf_release(packet);
    LED0_TOGGLE;
}


void* my_event_loop(void *arg)
{
    (void) arg;
    static msg_t _msg_q[MAIN_QUEUE_SIZE];
    msg_t msg, reply;
    reply.type = GNRC_NETAPI_MSG_TYPE_ACK;
    reply.content.value = -ENOTSUP;
    msg_init_queue(_msg_q, MAIN_QUEUE_SIZE);
    gnrc_pktsnip_t *pkt = NULL;
    struct gnrc_netreg_entry me_reg = { .demux_ctx = PORT, .target.pid = thread_getpid() };
    gnrc_netreg_register(GNRC_NETTYPE_UDP, &me_reg);

    while (1) {
        msg_receive(&msg);
        switch (msg.type) {
            case GNRC_NETAPI_MSG_TYPE_RCV:
                pkt = msg.content.ptr;
                _handle_incoming_pkt(pkt);
                break;
            case GNRC_NETAPI_MSG_TYPE_SET:
            case GNRC_NETAPI_MSG_TYPE_GET:
                msg_reply(&msg, &reply);
                break;
            default:
                break;
        }
    }

    return NULL;
}


static char udp_thread_stack[512];

__attribute__((used))
static void start_receiving(void) {
    puts("Starting the receiver");

    /* init receive thread */
    thread_create(
    udp_thread_stack, sizeof(udp_thread_stack),
    THREAD_PRIORITY_MAIN - 1, THREAD_CREATE_STACKTEST,
    my_event_loop, NULL, "udp loop");
}


int main(void)
{
    puts("Starting the application\n");

    static volatile uint32_t counter;
    gpio_init_int(BTN0_PIN, BTN0_MODE, GPIO_FALLING, on_button_pressed, (void*) &counter);

    init_bme(&bme680);

    int res = bme680_force_measurement(&bme680);
    if (res != BME680_OK) {
        printf("Could not start measurement for BME688, error code: %d\n", res);
        return -2;
    }

    int duration = bme680_get_duration(&bme680);
    xtimer_msleep(duration);

    res = bme680_get_data(&bme680, &bme680_data);
    if (res != BME680_OK) {
        printf("Could not read from BME688\n");
        return -3;
    }

    start_receiving();
    puts("Started the receiver\n");

    while(1){}
}
