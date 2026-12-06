/* Essai de "reveil" du mio: SET_INTERFACE + CLEAR_HALT + paquet MIDI sortant, puis lecture 0x81. usage: usbraw2 /dev/bus/usb/BBB/DDD secondes */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/usbdevice_fs.h>
static long readfor(int fd, int secs) {
  unsigned char buf[64]; long total = 0; time_t end = time(NULL) + secs;
  while (time(NULL) < end) { struct usbdevfs_bulktransfer bt = {.ep = 0x81, .len = sizeof buf, .timeout = 400, .data = buf}; int r = ioctl(fd, USBDEVFS_BULK, &bt);
    if (r > 0) { total += r; if (total < 100) { for (int i = 0; i < r; i++) printf("%02x ", buf[i]); printf("\n"); } } else if (r < 0 && errno != ETIMEDOUT) { perror("bulk"); break; } }
  return total;
}
int main(int argc, char **argv) {
  int fd = open(argv[1], O_RDWR); if (fd < 0) { perror("open"); return 1; } int secs = argc > 2 ? atoi(argv[2]) : 5, ifn = 1;
  struct usbdevfs_disconnect_claim dc; memset(&dc, 0, sizeof dc); dc.interface = ifn; if (ioctl(fd, USBDEVFS_DISCONNECT_CLAIM, &dc) < 0) { perror("claim"); return 1; }
  printf("1) lecture simple %d s: %ld octets\n", secs, readfor(fd, secs));
  struct usbdevfs_setinterface si = {.interface = ifn, .altsetting = 0}; printf("2) SET_INTERFACE alt0: %s\n", ioctl(fd, USBDEVFS_SETINTERFACE, &si) < 0 ? strerror(errno) : "ok");
  unsigned int ep = 0x81; printf("   CLEAR_HALT 0x81: %s\n", ioctl(fd, USBDEVFS_CLEAR_HALT, &ep) < 0 ? strerror(errno) : "ok"); ep = 0x01; ioctl(fd, USBDEVFS_CLEAR_HALT, &ep);
  printf("   lecture %d s: %ld octets\n", secs, readfor(fd, secs));
  unsigned char as[4] = {0x0f, 0xfe, 0, 0}, clk[4] = {0x0f, 0xf8, 0, 0}; struct usbdevfs_bulktransfer bo = {.ep = 0x01, .len = 4, .timeout = 500, .data = as};
  printf("3) ecriture ActiveSensing: %d\n", ioctl(fd, USBDEVFS_BULK, &bo)); bo.data = clk; printf("   ecriture Clock: %d\n", ioctl(fd, USBDEVFS_BULK, &bo));
  printf("   lecture %d s: %ld octets\n", secs, readfor(fd, secs));
  ioctl(fd, USBDEVFS_RELEASEINTERFACE, &ifn); struct usbdevfs_ioctl io = {.ifno = ifn, .ioctl_code = USBDEVFS_CONNECT, .data = NULL}; ioctl(fd, USBDEVFS_IOCTL, &io); return 0;
}
