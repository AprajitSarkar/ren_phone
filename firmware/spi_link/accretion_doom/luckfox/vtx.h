#pragma once
// vtx.h -- pengirim frame 320x200 lewat spidev. Include sekali saja (satu file .c).
// Pakai: vtx_open(...), lalu vtx_send(pixels, palet) tiap frame; tombol dari S3 ada di vtx_buttons.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>
#include "vframe.h"

static double now_s(void) {
  struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

// ---------- handshake lewat sysfs GPIO (edge rising + poll) ----------
static int hs_fd = -1;

static int write_file(const char* path, const char* s) {
  int fd = open(path, O_WRONLY);
  if (fd < 0) return -1;
  ssize_t r = write(fd, s, strlen(s));
  close(fd);
  return r < 0 ? -1 : 0;
}

static int hs_setup(int gpio) {
  char p[128], b[16];
  snprintf(p, sizeof p, "/sys/class/gpio/gpio%d", gpio);
  if (access(p, F_OK) != 0) {
    snprintf(b, sizeof b, "%d", gpio);
    if (write_file("/sys/class/gpio/export", b) < 0) {
      fprintf(stderr, "gagal export GPIO %d (sysfs GPIO tidak ada / pin dipakai driver lain): %s\n", gpio, strerror(errno));
      return -1;
    }
    usleep(150000);
  }
  snprintf(p, sizeof p, "/sys/class/gpio/gpio%d/direction", gpio);
  if (write_file(p, "in") < 0) { perror("direction"); return -1; }
  snprintf(p, sizeof p, "/sys/class/gpio/gpio%d/edge", gpio);
  if (write_file(p, "rising") < 0) { perror("edge"); return -1; }
  snprintf(p, sizeof p, "/sys/class/gpio/gpio%d/value", gpio);
  hs_fd = open(p, O_RDONLY);
  if (hs_fd < 0) { perror("value"); return -1; }
  return 0;
}

// 0 = HS tinggi, -1 = timeout, -2 = error
static int hs_wait(int timeout_ms) {
  struct pollfd pf;
  pf.fd = hs_fd; pf.events = POLLPRI | POLLERR; pf.revents = 0;
  for (;;) {
    char c = '0';
    lseek(hs_fd, 0, SEEK_SET);
    if (read(hs_fd, &c, 1) == 1 && c == '1') return 0;
    int r = poll(&pf, 1, timeout_ms);
    if (r == 0) return -1;
    if (r < 0 && errno != EINTR) return -2;
  }
}

static int      vtx_fd = -1;
static uint32_t vtx_hz;
static uint16_t vtx_seq, vtx_no;
static uint16_t vtx_buttons, vtx_s3_fps;
static uint32_t vtx_s3_drop;

static int vtx_open(const char* dev, uint32_t hz, int hs_gpio) {
  uint8_t mode = 0, bpw = 8;
  sl_crc_init();
  vtx_hz = hz;
  vtx_fd = open(dev, O_RDWR);
  if (vtx_fd < 0) { perror(dev); return -1; }
  if (ioctl(vtx_fd, SPI_IOC_WR_MODE, &mode) < 0 || ioctl(vtx_fd, SPI_IOC_WR_BITS_PER_WORD, &bpw) < 0 ||
      ioctl(vtx_fd, SPI_IOC_WR_MAX_SPEED_HZ, &vtx_hz) < 0) { perror("spidev"); return -1; }
  return hs_setup(hs_gpio);
}

// 0 = semua paket terkirim, -1 = S3 tidak siap / SPI error (frame dilewati)
static int vtx_send(const uint8_t* pix, const uint16_t* pal) {
  static uint8_t tx[SL_FRAME], rx[SL_FRAME];
  vtx_no++;
  for (int i = 0; i < VF_PKTS; i++) {
    uint16_t len = vf_pack(tx + SL_HDR, vtx_no, i, pix, pal);
    sl_seal(tx, SL_T_VIDEO, 0, ++vtx_seq, 0, len);
    if (hs_wait(500) != 0) return -1;
    struct spi_ioc_transfer tr;
    memset(&tr, 0, sizeof tr);
    tr.tx_buf = (unsigned long)tx; tr.rx_buf = (unsigned long)rx;
    tr.len = SL_FRAME; tr.speed_hz = vtx_hz; tr.bits_per_word = 8;
    if (ioctl(vtx_fd, SPI_IOC_MESSAGE(1), &tr) != SL_FRAME) return -1;
    sl_hdr_t h;
    if (sl_open(rx, &h) == SL_OK && h.type == SL_T_INPUT && h.len >= 8) {
      vtx_buttons = sl_get16(rx + SL_HDR);
      vtx_s3_fps  = sl_get16(rx + SL_HDR + 2);
      vtx_s3_drop = sl_get32(rx + SL_HDR + 4);
    }
  }
  return 0;
}
