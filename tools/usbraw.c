/* Test USB brut: lit l'endpoint bulk IN 0x81 du mio sans le pilote audio (usbfs). usage: usbraw /dev/bus/usb/BBB/DDD secondes */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/usbdevice_fs.h>
int main(int argc, char **argv) {
  int fd = open(argv[1], O_RDWR); if (fd < 0) { perror("open"); return 1; } int secs = argc > 2 ? atoi(argv[2]) : 8, ifn = 1;
  struct usbdevfs_disconnect_claim dc; memset(&dc, 0, sizeof dc); dc.interface = ifn; dc.flags = 0;
  if (ioctl(fd, USBDEVFS_DISCONNECT_CLAIM, &dc) < 0) { perror("disconnect_claim"); return 1; }
  printf("interface %d reclamee au pilote, lecture %d s sur EP 0x81\n", ifn, secs);
  unsigned char buf[64]; long total = 0, polls = 0; time_t end = time(NULL) + secs;
  while (time(NULL) < end) {
    struct usbdevfs_bulktransfer bt = {.ep = 0x81, .len = sizeof buf, .timeout = 500, .data = buf};
    int r = ioctl(fd, USBDEVFS_BULK, &bt); polls++;
    if (r > 0) { total += r; if (total < 200) { for (int i = 0; i < r; i++) printf("%02x ", buf[i]); printf("\n"); } }
    else if (r < 0 && errno != ETIMEDOUT) { perror("bulk"); break; }
  }
  printf("octets recus: %ld (%ld lectures)\n", total, polls);
  ioctl(fd, USBDEVFS_RELEASEINTERFACE, &ifn);
  struct usbdevfs_ioctl io = {.ifno = ifn, .ioctl_code = USBDEVFS_CONNECT, .data = NULL}; ioctl(fd, USBDEVFS_IOCTL, &io);
  return 0;
}
