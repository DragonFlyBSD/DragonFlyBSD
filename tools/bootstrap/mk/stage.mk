# Added to the upstream bootstrap-tools submake only.
stage=	${OBJTREE}/bootstrap${.CURDIR}/bin
bootstrap-tools-before: stage-host-tools
stage-host-tools: .PHONY
.for tool in ${HOST_BIN_COMMANDS}
	${LN} -fs /bin/${tool} ${BTOOLSDEST}/bin/${tool}
.endfor
.for tool in ${HOST_COMMANDS} egrep fgrep
	${LN} -fs /usr/bin/${tool} ${BTOOLSDEST}/usr/bin/${tool}
.endfor
.for tool in make install crunchide
	${LN} -fs ${stage}/${tool} ${BTOOLSDEST}/usr/bin/${tool}
.endfor
	${LN} -fs ${stage}/mtree ${BTOOLSDEST}/usr/sbin/mtree
	mkdir -p ${BTOOLSDEST}/usr/include/sys
.if ${.MAKE.OS} == "Linux"
	grep '^\#define[[:space:]]*_CTYPE_' ${.CURDIR}/include/ctype.h > \
	    ${BTOOLSDEST}/usr/include/dragonfly_ctype.h
.endif
.for header in tree.h spinlock.h
	${LN} -fs ${.CURDIR}/sys/sys/${header} ${BTOOLSDEST}/usr/include/sys/${header}
.endfor
