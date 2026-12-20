# $FreeBSD: head/usr.sbin/wpa/wpa_supplicant/Makefile 265420 2014-05-06 04:22:01Z imp $

.include "${.CURDIR}/../Makefile.inc"
.include "${.CURDIR}/../Makefile.crypto"

PROG=	wpa_supplicant
MAN=	wpa_supplicant.8 wpa_supplicant.conf.5
WARNS=	0

SRCS=	ctrl_iface_common.c dragonfly.c gas.c hw_features_common.c \
	ieee802_11_common.c ptksa_cache.c sae.c wpa_common.c aes-ctr.c aes-eax.c \
	aes-encblock.c aes-siv.c dh_groups.c ms_funcs.c random.c sha256-kdf.c \
	tls_openssl.c tls_openssl_ocsp.c driver_bsd.c driver_common.c \
	driver_wired.c driver_wired_common.c drivers.c chap.c eap_common.c \
	eap_fast_common.c eap_peap_common.c eap_psk_common.c eap_wsc_common.c \
	eap.c eap_fast.c eap_fast_pac.c eap_gtc.c eap_leap.c eap_methods.c \
	eap_mschapv2.c eap_otp.c eap_peap.c eap_psk.c eap_tls.c eap_tls_common.c \
	eap_ttls.c eap_wsc.c mschapv2.c eapol_supp_sm.c l2_packet_freebsd.c \
	pmksa_cache.c preauth.c wpa.c wpa_ft.c wpa_ie.c base64.c bitfield.c \
	common.c config.c crc32.c eloop.c ip_addr.c os_unix.c uuid.c wpa_debug.c \
	wpabuf.c http_client.c http_server.c httpread.c upnp_xml.c wps.c \
	wps_attr_build.c wps_attr_parse.c wps_attr_process.c wps_common.c \
	wps_dev_attr.c wps_enrollee.c wps_registrar.c wps_upnp.c wps_upnp_ap.c \
	wps_upnp_event.c wps_upnp_ssdp.c wps_upnp_web.c bss.c bssid_ignore.c \
	config_file.c ctrl_iface.c ctrl_iface_unix.c eap_register.c events.c \
	gas_query.c hs20_supplicant.c interworking.c main.c notify.c offchannel.c \
	op_classes.c robust_av.c rrm.c scan.c twt.c wmm_ac.c wnm_sta.c \
	wpa_supplicant.c wpas_glue.c wps_supplicant.c
SRCS+=	${CRSRCS} utils_config.c

CLEANFILES+=	utils_config.c

DPADD+=	${LIBPCAP}
LDADD+=	-lpcap

.include <bsd.prog.mk>

# Work around the flat object namespace: both upstream config.c files
# would produce config.o. Rename the utility copy to get utils_config.o.
utils_config.c: ${WPA_DISTDIR}/src/utils/config.c
	cp ${.ALLSRC} ${.TARGET}
