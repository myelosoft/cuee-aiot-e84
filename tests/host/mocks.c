/* stubs for everything api.c / rules.c / settings.c / time_sync.c call */
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "app_shared.h"
#include "storage.h"
#include "mqtt_client.h"
unsigned char g_shm[32768] __attribute__((aligned(8)));
unsigned char g_prev[2*160*120*2] __attribute__((aligned(8)));
unsigned char g_xbuf[0x20000] __attribute__((aligned(8)));
void (*g_delay_hook)(void);
TickType_t g_ticks;
struct tm g_rtc_tm; int g_rtc_set;
int g_led[2];
void board_led_set(uint32_t i,bool on){g_led[i]=on;} void board_led_toggle(uint32_t i){g_led[i]=!g_led[i];}
int g_compass_resets; void sensor_hub_request_compass_reset(void){g_compass_resets++;}
void board_cam_power(bool on){(void)on;}
bool board_cam_power_get(void){return false;}
static bool s_claim; void board_rs485_claim(bool on){s_claim=on;} bool board_rs485_claimed(void){return s_claim;}
void (*g_take_hook)(void);
bool net_request_join(const char*s,const char*p){(void)s;(void)p;return true;}
bool net_request_scan(void){return true;} bool net_request_ap(bool on){(void)on;return true;}
void net_note_http_request(void){} bool net_stack_ready(void){return false;}
bool net_forget(void){return true;}
static mqtt_cfg_t g_mc; void mqtt_get_config(mqtt_cfg_t*o){*o=g_mc;} const char*mqtt_set_config(const mqtt_cfg_t*c){g_mc=*c;return NULL;}
const char*mqtt_set_custom_ca(const char*p,size_t l){(void)p;(void)l;return NULL;} bool mqtt_has_custom_ca(void){return false;}
void mqtt_request_enable(bool on){(void)on;}
char g_ev_rule[64], g_ev_text[300]; int g_ev_n;
bool mqtt_event(const char*r,const char*t){snprintf(g_ev_rule,sizeof g_ev_rule,"%s",r);snprintf(g_ev_text,sizeof g_ev_text,"%s",t);g_ev_n++;return true;}
/* in-memory storage */
typedef struct { char path[64]; char *d; size_t n; } f_t;
static f_t fs[32]; int g_fail_writes; int g_writes;
static f_t *ff(const char*p){for(int i=0;i<32;i++) if(fs[i].d&&!strcmp(fs[i].path,p)) return &fs[i]; return NULL;}
bool storage_init(void){return true;} void storage_guard_arm(void){}
bool storage_ready(void){return true;} const char*storage_status(void){return "ok (host)";}
int storage_read(const char*p,void*b,size_t c){f_t*f=ff(p);if(!f)return -1;size_t n=f->n<c?f->n:c;memcpy(b,f->d,n);return (int)n;}
bool storage_write(const char*p,const void*b,size_t n){if(g_fail_writes>0){g_fail_writes--;return false;}f_t*f=ff(p);
  if(!f){for(int i=0;i<32;i++) if(!fs[i].d){f=&fs[i];break;}} if(!f)return false; free(f->d);
  snprintf(f->path,sizeof f->path,"%s",p);f->d=malloc(n+1);memcpy(f->d,b,n);f->n=n;g_writes++;return true;}
bool storage_remove(const char*p){f_t*f=ff(p);if(!f)return true;free(f->d);f->d=NULL;return true;}
bool storage_mkdir(const char*p){(void)p;return true;}
bool storage_info(storage_info_t*o){memset(o,0,sizeof*o);o->total_kb=53248;o->used_kb=12;return true;}
int storage_list(const char*dir,storage_list_fn fn,void*ctx){int n=0;size_t l=strlen(dir);
  for(int i=0;i<32;i++) if(fs[i].d&&!strncmp(fs[i].path,dir,l)&&fs[i].path[l]=='/'){fn(fs[i].path+l+1,(uint32_t)fs[i].n,ctx);n++;} return n;}
bool storage_format(void){for(int i=0;i<32;i++){free(fs[i].d);fs[i].d=NULL;}return true;}
