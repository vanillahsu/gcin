# The test environment. BASE can be debian:12 or debian:13.
ARG BASE=debian:13
FROM ${BASE}
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
      build-essential cmake pkg-config gettext procps locales \
      libgtk-4-dev libgtk-3-dev libgtk2.0-dev libxtst-dev libx11-dev libcurl4-openssl-dev \
      libanthy-dev anthy libchewing3-dev libayatana-appindicator3-dev \
      qt6-base-dev qt6-base-private-dev qtbase5-dev qtbase5-private-dev \
      xvfb xauth xdotool xclip openbox gdb python3 python3-xlib x11-utils qt6-wayland qtwayland5 weston \
    && localedef -i zh_TW -f UTF-8 zh_TW.UTF-8
ENV GCIN_TEST_CONTAINER=1 GCIN_TEST_NO_NETWORK=1
