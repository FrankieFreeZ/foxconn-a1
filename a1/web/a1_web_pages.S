#include "ui/web_variant.generated.h"

/* 网页和静态图片 都直接进入固件只读区，响应长度取两端地址之差。 */
.section .rodata.a1_web_pages,"a",%progbits
.macro EMBED_ASSET name, path
.global \name
.global \name\()_end
.type \name,%object
\name:
    .incbin "\path"
\name\()_end:
.size \name, .-\name
.endm

#if A1_WEB_FIREFLY
EMBED_ASSET page_setup, "a1/web/ui/firefly/setup.html.gz"
EMBED_ASSET page_ctrl, "a1/web/ui/firefly/control.html.gz"
#else
EMBED_ASSET page_setup, "a1/web/ui/setup.html.gz"
EMBED_ASSET page_ctrl, "a1/web/ui/control.html.gz"
#endif
EMBED_ASSET purifier_webp, "a1/web/ui/purifier.webp"

EMBED_ASSET favicon_ico, "a1/web/ui/favicon.ico"

.section .note.GNU-stack,"",%progbits
