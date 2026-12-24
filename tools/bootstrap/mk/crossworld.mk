# Public build.sh targets. Direct native make still uses Makefile.inc1.
# Keep the export destination out of recursive makes, which stage into obj.
_crossdest:=	${DESTDIR:U}
.MAKEOVERRIDES:=	${.MAKEOVERRIDES:NDESTDIR}
.MAKEFLAGS: -DNO_ALTCOMPILER
.if ${.MAKE.OS} == "DragonFly"
.include "${.CURDIR}/Makefile.inc1"
.else
.include "world.mk"
.endif
.if empty(_crossdest)
_crossdest:=	${DESTDIRBASE}/crossworld_${TARGET_ARCH}
.endif

# Use ld's sysroot-relative SEARCH_DIR entries in the generated linker scripts.
.for emulation in x86_64
XMAKE+=	_${emulation}_path="=/lib:=/usr/lib"
.endfor
XMAKE+=	_i386_path="=/lib/i386:=/usr/lib/i386"

_crossworld_stages=	_worldtmp _bootstrap-tools _obj _cross-tools _crossworld-headers _libraries _crossworld-rtld
buildcrossworld: .PHONY ${_crossworld_stages}
.ORDER: ${_crossworld_stages}

# The installed headers must survive removal of the source tree.
_crossworld-headers: .PHONY .MAKE
	cd ${.CURDIR} && ${WMAKE} SHARED=copies par-includes

_crossworld-rtld: .PHONY .MAKE
	cd ${.CURDIR}/libexec/rtld-elf && ${WMAKEENV} make depend && ${WMAKEENV} make all

installcrossworld: .PHONY
	sh ${.CURDIR}/tools/bootstrap/install-crossworld.sh ${CTOOLSDEST:Q} ${WORLDDEST:Q} \
	    ${WORLDDEST:Q}${.CURDIR:Q}/libexec/rtld-elf/ld-elf.so.2 ${_crossdest:Q}

crossworld: buildcrossworld installcrossworld
.ORDER: buildcrossworld installcrossworld
