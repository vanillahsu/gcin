# The test environment. BASE can be debian:12 or debian:13.
ARG BASE=debian:13
FROM ${BASE}
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends \
      build-essential cmake pkg-config gettext procps locales \
      libgtk-4-dev libgtk-3-dev libgtk2.0-dev libxtst-dev libx11-dev \
      libanthy-dev anthy libchewing3-dev libayatana-appindicator3-dev libicu-dev libjson-c-dev libfmt-dev git ca-certificates \
      cargo libsqlite3-dev \
      qt6-base-dev qt6-base-private-dev qtbase5-dev qtbase5-private-dev \
      xvfb xauth xdotool xclip openbox gdb python3 python3-xlib x11-utils qt6-wayland qtwayland5 weston \
      libwayland-dev libxkbcommon-dev wayland-protocols \
    && localedef -i zh_TW -f UTF-8 zh_TW.UTF-8
# McBopomofo's engine and tables, at the commit the module was written against
ARG MCBOPOMOFO_COMMIT=faa4972
RUN git clone -q https://github.com/openvanilla/fcitx5-mcbopomofo.git /opt/fcitx5-mcbopomofo \
    && git -C /opt/fcitx5-mcbopomofo checkout -q ${MCBOPOMOFO_COMMIT}
# Guanyinma (好打注音) from chichi77 KeyKey: only the core, the shared Cangjie
# headers, the model and the notices of the large repository. The crates are
# fetched here, since the tests run without a network. A cargo older than the
# rust-version it names (Debian 12 has 1.65) cannot build it, so the tests then
# run without it.
ARG KEYKEY_COMMIT=0f99c2ff90a64701af6e257bf68107c51fac12fc
RUN git init -q /opt/keykey && cd /opt/keykey \
    && git remote add origin https://github.com/polobread/KeyKey.git \
    && git sparse-checkout set --no-cone /LICENSE.txt /LICENSING.md /Source/Guanyinma/ /Source/Shared/Cangjie*.h \
         /Source/Distributions/Takao/CookedDatabase/KeyKey.db \
    && git fetch -q --depth 1 --filter=blob:none origin ${KEYKEY_COMMIT} && git checkout -q FETCH_HEAD \
    && need=$(sed -n 's/^rust-version *= *"\(.*\)"/\1/p' Source/Guanyinma/Cargo.toml) \
    && have=$(cargo --version | cut -d' ' -f2) \
    && if dpkg --compare-versions "$have" ge "$need"; then \
         cargo fetch --locked --manifest-path /opt/keykey/Source/Guanyinma/Cargo.toml; \
       else \
         echo "cargo $have is older than $need: the tests run without Guanyinma"; rm -rf /opt/keykey; \
       fi
ENV GCIN_TEST_CONTAINER=1
