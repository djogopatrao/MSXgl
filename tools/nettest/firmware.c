/* The network code of the yamanooto-rede firmware (rede.h and esp.h, unchanged) over a
 * simulated WiFi module. Packets come and go through fw_chegar() and fw_saiu(). */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t agora;
#define REDE_AGORA() agora
#define BYTE_NS 11636u
#define EXPORTA __attribute__((visibility("default")))

static struct { uint8_t b; uint32_t t; } serial[8192];
static unsigned serial_e, serial_s;
static uint32_t tx_fim;
static int wifi = 5, aberta, radio = 1, mudo, direto;   /* direto: serves the UNAPI, without the firmware */
static uint16_t porta_local;
static uint8_t meu_ip;
/* One TCP connection: 0 closed, 4 open, 7 closed by the other side; tcp_vez counts them */
static int tcp, tcp_recusar, dns_falha, tcp_vez, tcp_modo;    /* tcp_modo: port and options of the last one */
static uint8_t tcp_vem[16384], tcp_vai[16384];
static unsigned tcp_vem_n, tcp_vai_n;
typedef struct { uint8_t ip_porta[6]; uint16_t porta_local; uint8_t d[256]; uint16_t n; uint32_t t; } pacote_t;
static pacote_t chegados[64], saidos[64];
static unsigned chegados_n, saidos_n;

static void responder(uint8_t f, uint8_t erro, const uint8_t *d, unsigned n)
{
    for (unsigned i = 0; i < n + 4; ++i)
    {
        uint8_t c[4] = { f, erro, (uint8_t)(n >> 8), (uint8_t)n };
        serial[serial_e & 8191].b = i < 4 ? c[i] : d[i - 4];
        serial[serial_e++ & 8191].t = tx_fim + 60 + (i + 1) * BYTE_NS / 1000;
    }
}
static void enviar(const uint8_t *p, uint32_t n)
{
    uint8_t f = p[0], r[600];
    tx_fim = agora + n * BYTE_NS / 1000;
    if (f == 'g') { r[0] = (uint8_t)wifi; memcpy(r + 1, "rede", 5); responder(f, 0, r, 6); return; }
    unsigned tam = p[1] * 256u + p[2];
    if (n != tam + 3) abort();
    p += 3;
    if (mudo) return;
    if (f == 2)
    {
        radio = 1;
        const uint8_t ip[4] = { 10, 0, 0, meu_ip };
        responder(f, 0, wifi == 5 ? ip : (const uint8_t[4]){ 0 }, 4);
        return;
    }
    if (f == 3) { r[0] = wifi == 5 && radio ? 2 : 0; responder(f, 0, r, 1); return; }
    if (f == 10)
    {
        if (p[0] != 1 || !aberta) { responder(f, 11, 0, 0); return; }
        r[0] = (uint8_t)porta_local; r[1] = (uint8_t)(porta_local >> 8); r[2] = (uint8_t)chegados_n; r[3] = r[4] = 0;
        responder(f, 0, r, 5);
        return;
    }
    if (f == 206 || f == 6)              /* of the SM-X BIOS; of the firmware */
    {
        if (tam < 2 || (f == 206 && p[0])) abort();
        radio = 1;
        if (dns_falha || wifi != 5) { responder(f, 8, 0, 0); return; }
        responder(f, 0, (const uint8_t[4]){ 10, 0, 0, 250 }, 4);
        return;
    }
    if (f == 13)
    {
        if ((p[10] ? tam < 13 || p[tam - 1] : tam != 11) || (p[6] & p[7]) != 0xFF || p[0] != 10 || p[3] != 250) abort();
        if (wifi != 5) { responder(f, 2, 0, 0); return; }
        if (tcp) { responder(f, 9, 0, 0); return; }     /* one place only: finds forgotten connections */
        tcp_modo = (p[4] + p[5] * 256) * 100 + p[10];
        if (p[10]) tx_fim += 1800000;                   /* silent during the SSL handshake */
        if (tcp_recusar) { r[0] = (uint8_t)(tcp_recusar > 1 ? tcp_recusar : 0); responder(f, 11, r, 1); return; }
        tcp = 4; tcp_vem_n = tcp_vai_n = 0; ++tcp_vez;
        r[0] = 2; responder(f, 0, r, 1);
        return;
    }
    if (f == 14)
    {
        if (p[0] && (p[0] != 2 || !tcp)) { responder(f, 11, 0, 0); return; }
        tcp = 0; responder(f, 0, 0, 0);
        return;
    }
    if (f == 16)
    {
        if (p[0] != 2 || !tcp) { responder(f, 11, 0, 0); return; }
        memset(r, 0, 16); r[1] = tcp_vem_n ? 4 : (uint8_t)tcp; r[2] = (uint8_t)tcp_vem_n; r[3] = (uint8_t)(tcp_vem_n >> 8);
        responder(f, 0, r, 16);
        return;
    }
    if (f == 17)
    {
        if (tcp != 4) { responder(f, tcp ? 12 : 11, 0, 0); return; }
        if (tcp_vai_n + tam > sizeof tcp_vai) abort();
        memcpy(tcp_vai + tcp_vai_n, p + 2, tam - 2); tcp_vai_n += tam - 2;
        responder(f, 0, 0, 0);
        return;
    }
    if (f == 18)
    {
        if (!tcp) { responder(f, 11, 0, 0); return; }
        unsigned k = p[1] + p[2] * 256u;                /* no data: size 0 and no error, like the module */
        if (k > tcp_vem_n) k = tcp_vem_n;
        if (k > sizeof r - 2) k = sizeof r - 2;
        r[0] = r[1] = 0; memcpy(r + 2, tcp_vem, k);
        memmove(tcp_vem, tcp_vem + k, tcp_vem_n -= k);
        responder(f, 0, r, k ? k + 2 : 0);
        return;
    }
    if (f == 8)
    {
        if (wifi != 5 || !radio) { responder(f, 2, 0, 0); return; }
        if (aberta) { responder(f, 10, 0, 0); return; }
        aberta = 1; chegados_n = 0; porta_local = (uint16_t)(p[0] + p[1] * 256u);
        r[0] = 1; responder(f, 0, r, 1);
    }
    else if (f == 9) { aberta = 0; chegados_n = 0; responder(f, 0, 0, 0); }
    else if (f == 11)
    {
        if (!aberta) { responder(f, 2, 0, 0); return; }
        if (wifi != 5) { responder(f, 11, 0, 0); return; }
        if (saidos_n < 64)
        {
            pacote_t *s = &saidos[saidos_n++];
            memcpy(s->ip_porta, p + 1, 6); s->porta_local = porta_local; s->t = agora;
            s->n = (uint16_t)(tam - 7); memcpy(s->d, p + 7, tam - 7);
        }
        responder(f, 0, 0, 0);
    }
    else if (f == 12)
    {
        if (!aberta) { responder(f, 11, 0, 0); return; }
        if (!chegados_n) { responder(f, 3, 0, 0); return; }
        memcpy(r, chegados[0].ip_porta, 6); memcpy(r + 6, chegados[0].d, chegados[0].n);
        responder(f, 0, r, chegados[0].n + 6u);
        memmove(chegados, chegados + 1, --chegados_n * sizeof *chegados);
    }
    else abort();
}
static bool ler_serial(uint8_t *b)
{
    if (serial_s == serial_e || (int32_t)(agora - serial[serial_s & 8191].t) < 0) return false;
    *b = serial[serial_s++ & 8191].b;
    return true;
}
#define ESP_HW_ENVIAR(p, n) enviar(p, n)
#define ESP_HW_ENVIANDO()   ((int32_t)(tx_fim - agora) > 0)
#define ESP_HW_LER(b)       ler_serial(b)
#include "esp.h"

static rede_t r = { .diagnostico = 1 };
static esp_t e;

EXPORTA void fw_passo(uint32_t us)
{
    for (; us >= 40; us -= 40) { agora += 40; if (!direto) rede_servico(&r, &e); }
}
EXPORTA uint8_t fw_ler(int dado) { return rede_ler(&r, dado != 0); }
EXPORTA void fw_escrever(int dado, uint8_t v) { rede_escrever(&r, dado != 0, v); }
EXPORTA void fw_wifi(int ligado) { wifi = ligado ? 5 : 0; if (!ligado) aberta = 0; }
EXPORTA int fw_porta(void) { return aberta ? porta_local : 0; }
/* The module alone, as in the SM-X: a request and its answer. n = 0: use this mode. */
EXPORTA int fw_pedir(const uint8_t *p, int n, uint8_t *resp)
{
    direto = 1;
    if (!n) return 0;
    serial_s = serial_e;
    enviar(p, (uint32_t)n);
    for (n = 0; serial_s != serial_e; ++n) resp[n] = serial[serial_s++ & 8191].b;
    return n;
}
EXPORTA void fw_ip(int n) { meu_ip = (uint8_t)n; }
EXPORTA void fw_radio(int ligado) { radio = ligado; }
EXPORTA void fw_mudo(int sim) { mudo = sim; }
EXPORTA int fw_tcp(void) { return tcp ? tcp_vez * 10 + tcp : 0; }
EXPORTA int fw_tcp_opcoes(void) { return tcp_modo; }
EXPORTA void fw_tcp_modo(int recusar, int sem_dns) { tcp_recusar = recusar; dns_falha = sem_dns; }
EXPORTA void fw_tcp_cair(void) { if (tcp) tcp = 7; }
EXPORTA void fw_tcp_chegar(const uint8_t *d, int n)
{
    if (tcp != 4) return;
    if (tcp_vem_n + (unsigned)n > sizeof tcp_vem) abort();
    memcpy(tcp_vem + tcp_vem_n, d, (size_t)n); tcp_vem_n += (unsigned)n;
}
EXPORTA int fw_tcp_saiu(uint8_t *d) { int n = (int)tcp_vai_n; memcpy(d, tcp_vai, tcp_vai_n); tcp_vai_n = 0; return n; }
/* Packet to this MSX; de: IP (4) and port (2). */
EXPORTA void fw_chegar(const uint8_t *de, const uint8_t *d, int n)
{
    if (!aberta || chegados_n == 64 || n > 256) return;
    memcpy(chegados[chegados_n].ip_porta, de, 6);
    memcpy(chegados[chegados_n].d, d, (size_t)n);
    chegados[chegados_n++].n = (uint16_t)n;
}
EXPORTA uint32_t fw_agora(void) { return agora; }
/* When the next packet of fw_saiu() left. */
EXPORTA uint32_t fw_saiu_em(void) { return saidos[0].t; }
/* Take a packet sent; returns its size, or 0. */
EXPORTA int fw_saiu(uint8_t *para, uint16_t *de_porta, uint8_t *d)
{
    if (!saidos_n) return 0;
    int n = saidos[0].n;
    memcpy(para, saidos[0].ip_porta, 6); *de_porta = saidos[0].porta_local; memcpy(d, saidos[0].d, (size_t)n);
    memmove(saidos, saidos + 1, --saidos_n * sizeof *saidos);
    return n;
}
