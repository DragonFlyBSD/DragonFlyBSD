# Build the host tools next to dfmake, outside the buildworld scratch trees.
STAGE=	${MAKEOBJDIRPREFIX}/bootstrap${.CURDIR:H:H}

all: .PHONY .MAKE
	mkdir -p ${STAGE}/obj ${STAGE}/lib
	mkdir -p ${STAGE}/obj/sys
.for header in elf64.h elf_common.h elf_generic.h
	${LN} -fs ${.CURDIR:H:H}/sys/sys/${header} ${STAGE}/obj/sys/${header}
.endfor
	${MAKE} -C ${STAGE}/obj -f ${.CURDIR}/mk/host.mk all

# Keep makefs's target UFS declarations out of the other host tools.
image-tools: .PHONY .MAKE all
	mkdir -p ${STAGE}/makefs
	${MAKE} -C ${STAGE}/makefs -f ${.CURDIR}/mk/makefs.mk all
