# syntax=docker/dockerfile:1.7
#
# GPaste commit image. FROM the org base (debian trixie + clang-19 + libFuzzer).
# GPaste 51 needs glib >= 2.90, gtk4 >= 4.24, libadwaita >= 1.10 (hard deps of its top-level
# meson.build, even for the daemon library); trixie ships glib 2.84 / gtk 4.18, so those -dev
# packages (and their closure, incl. libc6) come from Debian sid. With SOURCE_DATE_EPOCH set the sid
# source is pinned to snapshot.debian.org at that date, like the base's own sources.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    if [ -n "$SOURCE_DATE_EPOCH" ]; then \
      uri="http://snapshot.debian.org/archive/debian/$(date -u -d "@$SOURCE_DATE_EPOCH" +%Y%m%dT%H%M%SZ)"; \
    else uri="http://deb.debian.org/debian"; fi; \
    printf 'Types: deb\nURIs: %s\nSuites: sid\nComponents: main\nSigned-By: /usr/share/keyrings/debian-archive-keyring.gpg\n' "$uri" \
      > /etc/apt/sources.list.d/sid.sources \
 && printf 'Package: *\nPin: release n=sid\nPin-Priority: 100\n' > /etc/apt/preferences.d/sid \
 && apt-get -o Acquire::Check-Valid-Until=false update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -yq --no-install-recommends -t sid \
      meson ninja-build pkg-config gettext libglib2.0-dev libglib2.0-bin libgtk-4-dev libadwaita-1-dev \
      libgcr-4-dev libsodium-dev libsqlite3-dev libsecret-1-dev libxfixes-dev libdbus-1-dev dbus-daemon \
      desktop-file-utils appstream \
 && rm -rf /var/lib/apt/lists/*
USER mayhem

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
