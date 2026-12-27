diff --git main.c main.c
index db28944..20cf2e0 100644
--- main.c
+++ main.c
@@ -71,6 +71,7 @@ GNU General Public License for more details.
 #include <strings.h>
 #include <netdb.h>
 #include <fcntl.h>
+#include "limited_broadcast.h"
 
 static int debug = 0;
 static char g_pidfile[128];
@@ -82,6 +83,7 @@ struct Iface {
     char* ifname;
     int ifindex;
     int raw_socket;
+    int limited_fd;
 };
 static struct Iface ifs[MAXIFS];
 static int maxifs = 0;
@@ -1626,6 +1628,7 @@ void display_usage(FILE *stream, const char *arg0) {
     fprintf(stream, "usage: %s [--id ID] [--port udp-port]\n"
             "       [--dev dev1] [--dev dev2] [--dev devX]\n"
             "       [-s IP] [--multicast ip1] [--multicast ipX]\n"
+            "       [--preserve-limited-broadcast]\n"
             "       [--msearch action[,search-term]]\n"
             "       [--blockcidr network-prefix/size]\n"
             "       [--allowcidr network-prefix/size]\n"
@@ -1686,6 +1689,9 @@ void display_help(const char *arg0) {
            "           value in which case the --msearch action will only apply to\n"
            "           that search-term. If no search-term is given this action\n"
            "           becomes the new default for packets with no matching ST.\n"
+           "  --preserve-limited-broadcast\n"
+           "           Keep 255.255.255.255 as the destination for limited\n"
+           "           broadcasts (default: use the subnet broadcast address).\n"
            "  --multicast IP   As well as listening for broadcasts the program\n"
            "                   will listen for and relay multicast packets\n"
            "                   using the specified multicast IP address(es).\n"
@@ -1720,6 +1726,7 @@ int main(int argc,char **argv) {
     FILE *pidfp;
     int forking = 0;
     int use_ttl_id = 0;
+    int preserve_limited = 0;
     u_int16_t port = 0;
     u_char id = 0;
     char* multicastAddrs[MAXMULTICAST];
@@ -1903,6 +1910,9 @@ srandom(time(NULL) ^ getpid());
                 DPRINT ("Set default M-SEARCH action to %s\n", get_msearch_action_name(action));
             }
         }
+        else if (strcmp(argv[i], "--preserve-limited-broadcast") == 0) {
+            preserve_limited = 1;
+        }
         else if ((strcmp(argv[i], "--ttl-id") == 0) ||
                  (strcmp(argv[i], "-t") == 0)) {
             use_ttl_id = 1;
@@ -2126,6 +2136,22 @@ srandom(time(NULL) ^ getpid());
             #endif
         }
 
+        if (preserve_limited) {
+            if (!(ifFlags & IFF_BROADCAST)) {
+                fprintf(stderr, "%s does not support broadcasts\n", iface->ifname);
+                exit(1);
+            }
+#ifdef __FreeBSD__
+            iface->limited_fd = open_broadcast_bpf(&basereq);
+            if (iface->limited_fd < 0) {
+                fprintf(stderr, "Cannot open BPF for %s: %s\n", iface->ifname, strerror(errno));
+                exit(1);
+            }
+#else
+            iface->limited_fd = iface->raw_socket; /* SO_BINDTODEVICE */
+#endif
+        }
+
         /* ... and count it */
         maxifs++;
     }
@@ -2241,6 +2267,8 @@ srandom(time(NULL) ^ getpid());
         service_proxy_messages(rcv);
 
         /* Receive a broadcast packet */
+        rcv_msg.msg_controllen = sizeof(pkt_infos);
+        rcv_msg.msg_namelen = sizeof(rcv_addr);
         int len = recvmsg(rcv,&rcv_msg,0);
         if (len <= 0) continue;    /* ignore broken packets */
 
@@ -2257,10 +2285,10 @@ srandom(time(NULL) ^ getpid());
             for (cmsg=CMSG_FIRSTHDR(&rcv_msg);cmsg;cmsg=CMSG_NXTHDR(&rcv_msg,cmsg)) {
                 #ifdef __FreeBSD__
                     if (cmsg->cmsg_type==IP_RECVTTL) {
-                        rcv_ttl = *(int *)CMSG_DATA(cmsg);
+                        rcv_ttl = *(u_char *)CMSG_DATA(cmsg);
                     }
                     if (cmsg->cmsg_type==IP_RECVTOS) {
-                        rcv_tos = *(int *)CMSG_DATA(cmsg);
+                        rcv_tos = *(u_char *)CMSG_DATA(cmsg);
                         found_rcv_tos = 1;
                     }
                     if (cmsg->cmsg_type==IP_RECVDSTADDR) {
@@ -2380,6 +2408,10 @@ srandom(time(NULL) ^ getpid());
             continue;
         }
 
+        int limited = preserve_limited && rcv_inaddr.s_addr == INADDR_BROADCAST;
+        if (limited && (rcv_msg.msg_flags & (MSG_TRUNC | MSG_CTRUNC)))
+            continue;
+
         // Check if we need to perform special M-SEARCH request handling
         proxyPort = 0;
         if ((default_msearch_action != MSEARCH_ACTION_FORWARD) || num_msearch_filters) {
@@ -2417,8 +2449,8 @@ srandom(time(NULL) ^ getpid());
             }
 
             struct in_addr toAddress;
-            if (rcv_inaddr.s_addr == INADDR_BROADCAST
-                || rcv_inaddr.s_addr == fromIface->dstaddr.s_addr) {
+            if (!limited && (rcv_inaddr.s_addr == INADDR_BROADCAST
+                || rcv_inaddr.s_addr == fromIface->dstaddr.s_addr)) {
                 // Received on interface broadcast address -- rewrite to new interface broadcast addr
                 toAddress = iface->dstaddr;
             } else {
@@ -2477,6 +2509,11 @@ srandom(time(NULL) ^ getpid());
             *(u_short*)(gram+24)=htons(UDPHEADER_LEN + len);
             *(u_short*)(gram+2)=htons(HEADER_LEN + len);
             #endif
+            if (limited) {
+                if (send_limited_broadcast(iface->limited_fd, gram, HEADER_LEN + len) < 0)
+                    perror("send limited broadcast");
+                continue;
+            }
             struct sockaddr_in sendAddr;
             sendAddr.sin_family = AF_INET;
             sendAddr.sin_port = htons(toPort);
