/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LIMITED_BROADCAST_H
#define LIMITED_BROADCAST_H

#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#ifdef __FreeBSD__
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <net/if.h>
#include <net/bpf.h>
#include <net/ethernet.h>
#include <unistd.h>
#endif

/* Both relays build a 20-byte IPv4 header followed by UDP and its payload.
 * Sum network-order words without assuming that the buffer is aligned. */
static uint16_t relay_checksum(const unsigned char *p, size_t len, uint32_t sum)
{
	while (len >= 2) {
		sum += (p[0] << 8) | p[1];
		p += 2;
		len -= 2;
	}
	if (len)
		sum += p[0] << 8;
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	return htons((uint16_t)~sum);
}

static void limited_checksums(unsigned char *ip, size_t len)
{
	uint16_t checksum;

	ip[10] = ip[11] = ip[26] = ip[27] = 0;
	checksum = relay_checksum(ip, 20, 0);
	memcpy(ip + 10, &checksum, 2);
	/* The two addresses at bytes 12..19 immediately precede the UDP
	 * datagram. Add the remaining pseudo-header words separately. */
	checksum = relay_checksum(ip + 12, len - 12, IPPROTO_UDP + len - 20);
	if (checksum == 0)
		checksum = 0xffff;
	memcpy(ip + 26, &checksum, 2);
}

#ifdef __FreeBSD__
/* IP_ONESBCAST selects by subnet address and resets the TTL to 1, losing
 * the optional TTL loop marker. Bind one write-only descriptor per NIC. */
static int open_broadcast_bpf(struct ifreq *req)
{
	unsigned int dlt;
	int fd = open("/dev/bpf", O_WRONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	if (ioctl(fd, BIOCSETIF, req) == 0 && ioctl(fd, BIOCGDLT, &dlt) == 0) {
		if (dlt == DLT_EN10MB)
			return fd;
		errno = EPROTONOSUPPORT;
	}
	int error = errno;
	close(fd);
	errno = error;
	return -1;
}
#endif

/* The caller supplies an interface-bound descriptor and a complete IPv4
 * packet addressed to INADDR_BROADCAST. Never fall back to a routed send. */
static int send_limited_broadcast(int fd, unsigned char *ip, size_t len)
{
	limited_checksums(ip, len);
#ifdef __FreeBSD__
	/* With BIOCSHDRCMPLT left off, FreeBSD supplies the interface MAC. */
	struct ether_header eth = {0};
	memset(eth.ether_dhost, 0xff, ETHER_ADDR_LEN);
	eth.ether_type = htons(ETHERTYPE_IP);
	struct iovec frame[] = {{&eth, sizeof(eth)}, {ip, len}};
	ssize_t written = writev(fd, frame, 2);
	size_t expected = sizeof(eth) + len;
#else
	/* Linux routes the all-ones destination on the SO_BINDTODEVICE NIC. */
	struct sockaddr_in dst = {0};
	dst.sin_family = AF_INET;
	dst.sin_addr.s_addr = INADDR_BROADCAST;
	memcpy(&dst.sin_port, ip + 22, 2);
	ssize_t written = sendto(fd, ip, len, 0, (struct sockaddr *)&dst, sizeof(dst));
	size_t expected = len;
#endif
	/* The raw-socket and proxy paths reuse this buffer with zero checksums. */
	ip[10] = ip[11] = ip[26] = ip[27] = 0;
	if (written < 0)
		return -1;
	if ((size_t)written != expected) {
		errno = EIO;
		return -1;
	}
	return 0;
}

#endif
