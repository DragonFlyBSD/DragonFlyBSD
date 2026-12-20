.include <bsd.dragonfly.mk>
WPA_DISTDIR=	${DF.SRCTOP}/contrib/wpa_supplicant

.PATH.c:	${WPA_DISTDIR}/wpa_supplicant \
		${.CURDIR}/.. \
		${WPA_DISTDIR}/src/common \
		${WPA_DISTDIR}/src/crypto \
		${WPA_DISTDIR}/src/drivers \
		${WPA_DISTDIR}/src/eap_common \
		${WPA_DISTDIR}/src/eap_peer \
		${WPA_DISTDIR}/src/eapol_supp \
		${WPA_DISTDIR}/src/l2_packet \
		${WPA_DISTDIR}/src/rsn_supp \
		${WPA_DISTDIR}/src/utils \
		${WPA_DISTDIR}/src/wps

CFLAGS+=-I${.CURDIR}
CFLAGS+=-I${WPA_DISTDIR}/src \
	-I${WPA_DISTDIR}/src/utils

CFLAGS+=-DCONFIG_BACKEND_FILE \
        -DCONFIG_CTRL_IFACE \
        -DCONFIG_CTRL_IFACE_UNIX \
        -DCONFIG_DEBUG_FILE \
        -DCONFIG_DEBUG_SYSLOG \
        -DCONFIG_DELAYED_MIC_ERROR_REPORT \
        -DCONFIG_DES \
        -DCONFIG_DRIVER_BSD \
        -DCONFIG_DRIVER_WIRED \
        -DCONFIG_ECC \
        -DCONFIG_GAS \
        -DCONFIG_HMAC_SHA256_KDF \
        -DCONFIG_HS20 \
        -DCONFIG_IEEE80211R \
        -DCONFIG_INTERWORKING \
        -DCONFIG_MATCH_IFACE \
        -DCONFIG_OFFCHANNEL \
        -DCONFIG_SAE \
        -DCONFIG_SHA256 \
        -DCONFIG_SMARTCARD \
        -DCONFIG_WNM \
        -DCONFIG_WPS \
        -DCONFIG_WPS_UPNP \
        -DCRYPTO_RSA_OAEP_SHA256 \
        -DEAP_FAST \
        -DEAP_GTC \
        -DEAP_LEAP \
        -DEAP_MSCHAPv2 \
        -DEAP_OTP \
        -DEAP_PEAP \
        -DEAP_PSK \
        -DEAP_TLS \
        -DEAP_TLS_OPENSSL \
        -DEAP_TTLS \
        -DEAP_WSC \
        -DIEEE8021X_EAPOL \
        -DPKCS12_FUNCS \
        -DTLS_DEFAULT_CIPHERS=\""DEFAULT:!EXP:!LOW"\"

WARNS?=	1

.include "../Makefile.inc"
