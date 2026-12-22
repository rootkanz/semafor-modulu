/* test_exclusive_threads ile aynı iş yükü; tek fark: semafor açık/kapalı */
#define _GNU_SOURCE
#include "ksem.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static ksem_manager_t *m; static ksem_id_t s; static volatile long c; static int korumali;
static void ok(ksem_status_t st){ if(st){fprintf(stderr,"%s\n",ksem_strerror(st));exit(1);} }
static void *is(void *a){ (void)a; ok(ksem_worker_register(m));
 for(int i=0;i<1000;i++){ if(korumali)ok(ksem_wait(m,s)); long v=c; if(i%50==0)usleep(10); c=v+1; if(korumali)ok(ksem_post(m,s)); }
 ok(ksem_worker_unregister(m)); return NULL; }
int main(void){ for(korumali=0;korumali<2;korumali++) for(int r=0;r<5;r++){ c=0; pthread_t t[20];
 ok(ksem_manager_create(KSEM_MODE_THREAD,&m)); ok(ksem_create_resource(m,1,0,&s));
 for(int i=0;i<20;i++)pthread_create(&t[i],0,is,0); for(int i=0;i<20;i++)pthread_join(t[i],0);
 ok(ksem_manager_destroy(m)); printf("%s %ld\n",korumali?"semaforlu":"semaforsuz",c);} }
