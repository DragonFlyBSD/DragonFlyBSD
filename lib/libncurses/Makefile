SUBDIR=	libncurses \
	libpanel \
	libncursesw \
	libpanelw
SUBDIR_ORDERED=	# max parallelism

# only needed to build share/terminfo
.if !defined(NO_SHARE)
SUBDIR+=	libtic tic_next
SUBDIR_ORDERED=	libtic tic_next
.endif

.include <bsd.subdir.mk>
