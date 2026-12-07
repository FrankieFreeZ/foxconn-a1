NAME := App_a1

$(NAME)_SOURCES := main.c \
                  core/a1_config.c \
                  core/a1_filter.c \
                  hardware/a1_hardware.c \
                  hardware/a1_dht11.c \
                  web/a1_http.c \
                  web/a1_web_pages.S \
                  hardware/a1_led.c \
                  network/a1_mqtt.c \
                  network/a1_ha.c \
                  network/a1_bemfa.c \
                  web/a1_ota.c \
                  hardware/a1_panel.c \
                  core/a1_schedule.c \
                  network/a1_wifi.c

$(NAME)_COMPONENTS := daemons/http_server protocols/mqtt protocols/SNTP daemons/ota_server

# 网页或静态资源更新后，重新嵌入固件。
$(NAME)_PRE_BUILD_TARGETS := a1/web/ui/web_variant.generated.h \
                           a1/web/ui/firefly/setup.html.gz a1/web/ui/firefly/control.html.gz \
                           a1/web/ui/setup.html.gz a1/web/ui/control.html.gz a1/web/ui/purifier.webp a1/web/ui/favicon.ico
