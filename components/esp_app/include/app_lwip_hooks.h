#ifndef APP_LWIP_HOOKS_H
#define APP_LWIP_HOOKS_H

#ifdef __cplusplus
extern "C" {
#endif

struct pbuf;
struct netif;

int app_lwip_hook_ip4_input(struct pbuf *p, struct netif *inp);

#define LWIP_HOOK_IP4_INPUT(pbuf, input_netif) app_lwip_hook_ip4_input((pbuf), (input_netif))

#ifdef __cplusplus
}
#endif

#endif /* APP_LWIP_HOOKS_H */
