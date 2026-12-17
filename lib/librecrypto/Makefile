# This version of librecrypto is from LibreSSL
CFLAGS+=	-I${.CURDIR}/../../crypto/libressl/crypto/hidden
.include "Makefile.inc"

LIB= 		private_crypto
SHLIB_MAJOR=	57
PRIVATELIB=	shpub

SHLIBDIR?=	/lib
WARNS?=		2
NO_STRICT_ALIASING=

INCS+=  	aes.h asn1.h asn1t.h bio.h blowfish.h bn.h
INCS+=  	buffer.h camellia.h cast.h chacha.h cmac.h cms.h comp.h conf.h
INCS+=  	crypto.h ct.h curve25519.h des.h dh.h dsa.h
INCS+=  	ec.h ecdh.h ecdsa.h engine.h err.h evp.h
INCS+=  	hkdf.h hmac.h idea.h kdf.h lhash.h md4.h md5.h mlkem.h modes.h
INCS+=		obj_mac.h objects.h ocsp.h
INCS+=		opensslconf.h opensslfeatures.h opensslv.h ossl_typ.h
INCS+=  	pem.h pkcs12.h pkcs7.h poly1305.h posix_time.h rand.h rc2.h rc4.h
INCS+=  	ripemd.h rsa.h safestack.h sha.h sm3.h sm4.h stack.h
INCS+=  	ts.h txt_db.h ui.h x509.h x509_vfy.h
INCS+=  	x509v3.h
INCSDIR=	${INCLUDEDIR}/priv/openssl

CFLAGS+=	-DLIBRESSL_INTERNAL -DLIBRESSL_CRYPTO_INTERNAL
CFLAGS+=	-D__STRICT_ALIGNMENT

CFLAGS+=	-I${LCRYPTO_SRC}/aes
CFLAGS+=	-I${LCRYPTO_SRC}/asn1
CFLAGS+=	-I${LCRYPTO_SRC}/bio
CFLAGS+=	-I${LCRYPTO_SRC}/bn
CFLAGS+=	-I${LCRYPTO_SRC}/bytestring
CFLAGS+=	-I${LCRYPTO_SRC}/conf
CFLAGS+=	-I${LCRYPTO_SRC}/curve25519
CFLAGS+=	-I${LCRYPTO_SRC}/dh
CFLAGS+=	-I${LCRYPTO_SRC}/dsa
CFLAGS+=	-I${LCRYPTO_SRC}/ec
CFLAGS+=	-I${LCRYPTO_SRC}/ecdh
CFLAGS+=	-I${LCRYPTO_SRC}/ecdsa
CFLAGS+=	-I${LCRYPTO_SRC}/err
CFLAGS+=	-I${LCRYPTO_SRC}/evp
CFLAGS+=	-I${LCRYPTO_SRC}/hmac
CFLAGS+=	-I${LCRYPTO_SRC}/lhash
CFLAGS+=	-I${LCRYPTO_SRC}/mlkem
CFLAGS+=	-I${LCRYPTO_SRC}/modes
CFLAGS+=	-I${LCRYPTO_SRC}/ocsp
CFLAGS+=	-I${LCRYPTO_SRC}/pkcs12
CFLAGS+=	-I${LCRYPTO_SRC}/rsa
CFLAGS+=	-I${LCRYPTO_SRC}/sha
CFLAGS+=	-I${LCRYPTO_SRC}/stack
CFLAGS+=	-I${LCRYPTO_SRC}/x509

FLAGS_GROUPS=	asms crypto chacha syslog
asms_FLAGS=	-DHAVE_GNU_STACK
asms_FLAGS_FILES=${CRYPTO_ASM:M*.S}

crypto_FLAGS_FILES=${CRYPTO_DIRECT} ${CRYPTO_ASM}
crypto_FLAGS=	-I${LCRYPTO_SRC}/arch/amd64
crypto_FLAGS+=	-I${LCRYPTO_SRC}/bn/arch/amd64

# The compatibility shim forwards to the libc vsyslog().
syslog_FLAGS_FILES=	crypto_legacy.c syslog_r.c
syslog_FLAGS=		-include compat/syslog.h -DHAVE_SYSLOG=1 -DHAVE_VSYSLOG=1
syslog_FLAGS+=		-I${LCRYPTO_SRC}/arch/amd64

# chacha.c includes chacha-merged.c, which uses OpenBSD's __bounded__.
chacha_FLAGS_FILES=	chacha.c
chacha_FLAGS=	'-D__bounded__(x,y,z)='

# DragonFly base assumes x86_64.
# Do not use assembly with -flto.
.if !empty(CFLAGS:M-flto*)
crypto_FLAGS+=	-DOPENSSL_NO_ASM
CRYPTO_ASM=
.else
crypto_FLAGS+=	-DLIBRESSL_USE_AES_ASSEMBLY -DLIBRESSL_USE_BN_ASSEMBLY \
	-DLIBRESSL_USE_GCM_ASSEMBLY -DLIBRESSL_USE_RC4_ASSEMBLY \
	-DLIBRESSL_USE_SHA_ASSEMBLY -DOPENSSL_BN_ASM_MONT -DOPENSSL_BN_ASM_MONT5

# crypto/aes/
CRYPTO_ASM=	aes_amd64.c aes-elf-x86_64.S aesni-elf-x86_64.S

# crypto/bn/
CRYPTO_ASM+=	modexp512-elf-x86_64.S mont-elf-x86_64.S \
	mont5-elf-x86_64.S

# crypto/bn/arch/amd64/
CRYPTO_ASM+=	bignum_add.S bignum_cmadd.S bignum_cmul.S bignum_modadd.S \
	bignum_modsub.S bignum_mul_4_8_alt.S bignum_mul_4_8.S \
	bignum_mul_6_12_alt.S bignum_mul_6_12.S bignum_mul_8_16_alt.S \
	bignum_mul_8_16.S bignum_mul.S bignum_sqr_4_8_alt.S bignum_sqr_4_8.S \
	bignum_sqr_6_12_alt.S bignum_sqr_6_12.S bignum_sqr_8_16_alt.S \
	bignum_sqr_8_16.S bignum_sqr.S bignum_sub.S bn_arch.c word_clz.S

# crypto/modes/
CRYPTO_ASM+=	gcm128_amd64.c ghash-elf-x86_64.S

# crypto/rc4/
CRYPTO_ASM+=	rc4-elf-x86_64.S

# crypto/sha/
CRYPTO_ASM+=	sha1_amd64_generic.S sha1_amd64_shani.S sha1_amd64.c \
	sha256_amd64_generic.S sha256_amd64_shani.S sha256_amd64.c \
	sha512_amd64_generic.S sha512_amd64.c
.endif

# Sources common to both builds, including amd64 CPU-capability detection.

# crypto/
CRYPTO_DIRECT=	crypto_err.c crypto_ex_data.c crypto_init.c \
	crypto_legacy.c crypto_lock.c crypto_memory.c

# crypto/aes/
CRYPTO_DIRECT+=	aes_core.c aes.c

# crypto/arch/amd64/
CRYPTO_DIRECT+=	crypto_cpu_caps.c

# crypto/asn1/
CRYPTO_DIRECT+=	a_bitstr.c a_enum.c a_int.c a_mbstr.c a_object.c \
	a_octet.c a_pkey.c a_print.c a_pubkey.c a_strex.c a_string.c \
	a_strnid.c a_time_posix.c a_time_tm.c a_time.c a_type.c a_utf8.c \
	asn_mime.c asn_moid.c asn1_err.c asn1_gen.c asn1_item.c asn1_lib.c \
	asn1_old_lib.c asn1_old.c asn1_par.c asn1_types.c bio_asn1.c \
	bio_ndef.c p5_pbe.c p5_pbev2.c p8_pkey.c t_crl.c t_req.c t_spki.c \
	t_x509.c t_x509a.c tasn_dec.c tasn_enc.c tasn_fre.c tasn_new.c \
	tasn_prn.c tasn_typ.c tasn_utl.c x_algor.c x_attrib.c x_bignum.c \
	x_crl.c x_exten.c x_long.c x_name.c x_pubkey.c x_req.c x_sig.c \
	x_spki.c x_val.c x_x509.c x_x509a.c

# crypto/bf/
CRYPTO_DIRECT+=	blowfish.c

# crypto/bio/
CRYPTO_DIRECT+=	b_dump.c b_posix.c b_print.c b_sock.c bf_buff.c \
	bf_nbio.c bf_null.c bio_cb.c bio_err.c bio_lib.c bio_meth.c bss_acpt.c \
	bss_bio.c bss_conn.c bss_dgram.c bss_fd.c bss_file.c bss_mem.c \
	bss_null.c bss_sock.c

# crypto/bn/
CRYPTO_DIRECT+=	bn_add_sub.c bn_add.c bn_bpsw.c bn_const.c bn_convert.c \
	bn_ctx.c bn_div.c bn_err.c bn_exp.c bn_gcd.c bn_isqrt.c bn_kron.c \
	bn_lib.c bn_mod_sqrt.c bn_mod_words.c bn_mod.c bn_mont.c bn_mul.c \
	bn_prime.c bn_primitives.c bn_print.c bn_rand.c bn_recp.c bn_shift.c \
	bn_small_primes.c bn_sqr.c bn_word.c

# crypto/buffer/
CRYPTO_DIRECT+=	buf_err.c buffer.c

# crypto/bytestring/
CRYPTO_DIRECT+=	bs_ber.c bs_cbb.c bs_cbs.c

# crypto/camellia/
CRYPTO_DIRECT+=	camellia.c

# crypto/cast/
CRYPTO_DIRECT+=	cast.c

# crypto/chacha/
CRYPTO_DIRECT+=	chacha.c

# crypto/cmac/
CRYPTO_DIRECT+=	cm_ameth.c cm_pmeth.c cmac.c

# crypto/cms/
CRYPTO_DIRECT+=	cms_asn1.c cms_att.c cms_dd.c cms_enc.c cms_env.c \
	cms_err.c cms_ess.c cms_io.c cms_kari.c cms_lib.c cms_pwri.c cms_sd.c \
	cms_smime.c

# crypto/conf/
CRYPTO_DIRECT+=	conf_api.c conf_def.c conf_err.c conf_lib.c conf_mod.c \
	conf_sap.c

# crypto/ct/
CRYPTO_DIRECT+=	ct_b64.c ct_err.c ct_log.c ct_oct.c ct_policy.c \
	ct_prn.c ct_sct_ctx.c ct_sct.c ct_vfy.c ct_x509v3.c

# crypto/curve25519/
CRYPTO_DIRECT+=	curve25519-generic.c curve25519.c

# crypto/des/
CRYPTO_DIRECT+=	des_cksum.c des_enc.c des_fcrypt.c des_key.c des.c

# crypto/dh/
CRYPTO_DIRECT+=	dh_ameth.c dh_asn1.c dh_check.c dh_err.c dh_gen.c \
	dh_key.c dh_lib.c dh_pmeth.c

# crypto/dsa/
CRYPTO_DIRECT+=	dsa_ameth.c dsa_asn1.c dsa_err.c dsa_gen.c dsa_key.c \
	dsa_lib.c dsa_meth.c dsa_ossl.c dsa_pmeth.c dsa_prn.c

# crypto/ec/
CRYPTO_DIRECT+=	ec_ameth.c ec_asn1.c ec_convert.c ec_curve.c ec_err.c \
	ec_field.c ec_key.c ec_lib.c ec_mult.c ec_pmeth.c eck_prn.c \
	ecp_hp_methods.c ecp_methods.c ecx_methods.c

# crypto/ecdh/
CRYPTO_DIRECT+=	ecdh.c

# crypto/ecdsa/
CRYPTO_DIRECT+=	ecdsa.c

# crypto/engine/
CRYPTO_DIRECT+=	engine_stubs.c

# crypto/err/
CRYPTO_DIRECT+=	err_all.c err_prn.c err.c

# crypto/evp/
CRYPTO_DIRECT+=	bio_b64.c bio_enc.c bio_md.c e_aes.c e_bf.c \
	e_camellia.c e_cast.c e_chacha.c e_chacha20poly1305.c e_des.c e_des3.c \
	e_idea.c e_null.c e_rc2.c e_rc4.c e_sm4.c e_xcbc_d.c evp_aead.c \
	evp_cipher.c evp_digest.c evp_encode.c evp_err.c evp_key.c evp_names.c \
	evp_pbe.c evp_pkey.c m_md4.c m_md5_sha1.c m_md5.c m_null.c m_ripemd.c \
	m_sha1.c m_sha3.c m_sigver.c m_sm3.c p_legacy.c p_lib.c p_sign.c \
	p_verify.c pmeth_fn.c pmeth_gn.c pmeth_lib.c

# crypto/hkdf/
CRYPTO_DIRECT+=	hkdf.c

# crypto/hmac/
CRYPTO_DIRECT+=	hm_ameth.c hm_pmeth.c hmac.c

# crypto/idea/
CRYPTO_DIRECT+=	idea.c

# crypto/kdf/
CRYPTO_DIRECT+=	hkdf_evp.c kdf_err.c tls1_prf.c

# crypto/lhash/
CRYPTO_DIRECT+=	lhash.c

# crypto/md4/
CRYPTO_DIRECT+=	md4.c

# crypto/md5/
CRYPTO_DIRECT+=	md5.c

# crypto/mlkem/
CRYPTO_DIRECT+=	mlkem_internal.c mlkem_key.c mlkem.c

# crypto/modes/
CRYPTO_DIRECT+=	cbc128.c ccm128.c cfb128.c ctr128.c gcm128.c ofb128.c \
	xts128.c

# crypto/objects/
CRYPTO_DIRECT+=	obj_dat.c obj_err.c obj_lib.c obj_xref.c

# crypto/ocsp/
CRYPTO_DIRECT+=	ocsp_asn.c ocsp_cl.c ocsp_err.c ocsp_ext.c ocsp_ht.c \
	ocsp_lib.c ocsp_prn.c ocsp_srv.c ocsp_vfy.c

# crypto/pem/
CRYPTO_DIRECT+=	pem_all.c pem_err.c pem_info.c pem_lib.c pem_oth.c \
	pem_pk8.c pem_pkey.c pem_sign.c pem_x509.c pem_xaux.c pvkfmt.c

# crypto/pkcs12/
CRYPTO_DIRECT+=	p12_add.c p12_asn.c p12_attr.c p12_crt.c p12_decr.c \
	p12_init.c p12_key.c p12_kiss.c p12_mutl.c p12_npas.c p12_p8d.c \
	p12_p8e.c p12_sbag.c p12_utl.c pk12err.c

# crypto/pkcs7/
CRYPTO_DIRECT+=	pk7_asn1.c pk7_attr.c pk7_doit.c pk7_lib.c pk7_mime.c \
	pk7_smime.c pkcs7err.c

# crypto/poly1305/
CRYPTO_DIRECT+=	poly1305.c

# crypto/rand/
CRYPTO_DIRECT+=	rand_err.c rand_lib.c randfile.c

# crypto/rc2/
CRYPTO_DIRECT+=	rc2.c

# crypto/rc4/
CRYPTO_DIRECT+=	rc4.c

# crypto/ripemd/
CRYPTO_DIRECT+=	ripemd.c

# crypto/rsa/
CRYPTO_DIRECT+=	rsa_ameth.c rsa_asn1.c rsa_blinding.c rsa_chk.c \
	rsa_eay.c rsa_err.c rsa_gen.c rsa_lib.c rsa_meth.c rsa_none.c \
	rsa_oaep.c rsa_pk1.c rsa_pmeth.c rsa_prn.c rsa_pss.c rsa_saos.c \
	rsa_sign.c rsa_x931.c

# crypto/sha/
CRYPTO_DIRECT+=	sha1.c sha256.c sha3.c sha512.c

# crypto/sm3/
CRYPTO_DIRECT+=	sm3.c

# crypto/sm4/
CRYPTO_DIRECT+=	sm4.c

# crypto/stack/
CRYPTO_DIRECT+=	stack.c

# crypto/ts/
CRYPTO_DIRECT+=	ts_asn1.c ts_conf.c ts_err.c ts_lib.c ts_req_print.c \
	ts_req_utils.c ts_rsp_print.c ts_rsp_sign.c ts_rsp_utils.c \
	ts_rsp_verify.c ts_verify_ctx.c

# crypto/txt_db/
CRYPTO_DIRECT+=	txt_db.c

# crypto/ui/
CRYPTO_DIRECT+=	ui_err.c ui_lib.c ui_null.c ui_openssl.c

# crypto/x509/
CRYPTO_DIRECT+=	by_dir.c by_file.c by_mem.c x_all.c x509_addr.c \
	x509_akey.c x509_akeya.c x509_alt.c x509_asid.c x509_att.c \
	x509_bcons.c x509_bitst.c x509_cmp.c x509_conf.c x509_constraints.c \
	x509_cpols.c x509_crld.c x509_d2.c x509_def.c x509_err.c x509_ext.c \
	x509_extku.c x509_genn.c x509_ia5.c x509_info.c x509_int.c \
	x509_issuer_cache.c x509_lib.c x509_lu.c x509_ncons.c x509_obj.c \
	x509_ocsp.c x509_pcons.c x509_pku.c x509_pmaps.c x509_policy.c \
	x509_prn.c x509_purp.c x509_r2x.c x509_req.c x509_set.c x509_siginfo.c \
	x509_skey.c x509_trs.c x509_txt.c x509_utl.c x509_v3.c x509_verify.c \
	x509_vfy.c x509_vpm.c x509cset.c x509name.c x509rset.c x509spki.c \
	x509type.c

SRCS=${CRYPTO_ASM} ${CRYPTO_DIRECT} syslog_r.c

.PATH: ${LCRYPTO_SRC} \
	${LCRYPTO_SRC}/aes \
	${LCRYPTO_SRC}/arch/amd64 \
	${LCRYPTO_SRC}/asn1 \
	${LCRYPTO_SRC}/bf \
	${LCRYPTO_SRC}/bio \
	${LCRYPTO_SRC}/bn \
	${LCRYPTO_SRC}/bn/arch/amd64 \
	${LCRYPTO_SRC}/buffer \
	${LCRYPTO_SRC}/bytestring \
	${LCRYPTO_SRC}/camellia \
	${LCRYPTO_SRC}/cast \
	${LCRYPTO_SRC}/chacha \
	${LCRYPTO_SRC}/cmac \
	${LCRYPTO_SRC}/cms \
	${LCRYPTO_SRC}/conf \
	${LCRYPTO_SRC}/ct \
	${LCRYPTO_SRC}/curve25519 \
	${LCRYPTO_SRC}/des \
	${LCRYPTO_SRC}/dh \
	${LCRYPTO_SRC}/dsa \
	${LCRYPTO_SRC}/ec \
	${LCRYPTO_SRC}/ecdh \
	${LCRYPTO_SRC}/ecdsa \
	${LCRYPTO_SRC}/engine \
	${LCRYPTO_SRC}/err \
	${LCRYPTO_SRC}/evp \
	${LCRYPTO_SRC}/hkdf \
	${LCRYPTO_SRC}/hmac \
	${LCRYPTO_SRC}/idea \
	${LCRYPTO_SRC}/kdf \
	${LCRYPTO_SRC}/lhash \
	${LCRYPTO_SRC}/md4 \
	${LCRYPTO_SRC}/md5 \
	${LCRYPTO_SRC}/mlkem \
	${LCRYPTO_SRC}/modes \
	${LCRYPTO_SRC}/objects \
	${LCRYPTO_SRC}/ocsp \
	${LCRYPTO_SRC}/pem \
	${LCRYPTO_SRC}/pkcs12 \
	${LCRYPTO_SRC}/pkcs7 \
	${LCRYPTO_SRC}/poly1305 \
	${LCRYPTO_SRC}/rand \
	${LCRYPTO_SRC}/rc2 \
	${LCRYPTO_SRC}/rc4 \
	${LCRYPTO_SRC}/ripemd \
	${LCRYPTO_SRC}/rsa \
	${LCRYPTO_SRC}/sha \
	${LCRYPTO_SRC}/sm3 \
	${LCRYPTO_SRC}/sm4 \
	${LCRYPTO_SRC}/stack \
	${LCRYPTO_SRC}/ts \
	${LCRYPTO_SRC}/txt_db \
	${LCRYPTO_SRC}/ui \
	${LCRYPTO_SRC}/x509 \
	${LCRYPTO_SRC}/compat \
	${LIBRESSL_SRC}/include/openssl

.include <bsd.lib.mk>
