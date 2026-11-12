# Build environment for MPQDraft releases: MXE with a static, 32-bit Qt 5.
#
# Building Qt takes hours, so this image is built once and reused by the
# release workflow, which then only has to compile MPQDraft. It's rebuilt by
# .github/workflows/mxe-image.yml whenever this file changes. To update Qt or
# the compiler, change MXE_COMMIT to a newer commit of
# https://github.com/mxe/mxe.
#
# To build MPQDraft locally with it, from the repository's root:
#   docker build -t mpqdraft-mxe tools/mxe   (add --build-arg JOBS=4 if short of memory)
#   docker run --rm -v "$PWD:/src" -w /src mpqdraft-mxe sh -c \
#     'i686-w64-mingw32.static-cmake -S src -B build-docker -DCMAKE_BUILD_TYPE=Release && i686-w64-mingw32.static-cmake --build build-docker --parallel'

FROM ubuntu:22.04

ARG MXE_COMMIT=2aee51f3f70af6bdf2cb284341465a6b74ad0fd7
ARG MXE_TARGET=i686-w64-mingw32.static
# How many jobs to build with at once. Defaults to one per CPU core. Building
# GCC takes a lot of memory per job, so lower this on machines short of memory,
# for example with --build-arg JOBS=4.
ARG JOBS=

# MXE's requirements for Ubuntu, from https://mxe.cc/#requirements-debian,
# plus PyYAML, which newer MXE versions also check for
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      autoconf automake autopoint bash bison bzip2 ca-certificates flex g++ \
      g++-multilib gettext git gperf intltool libc6-dev-i386 \
      libgdk-pixbuf2.0-dev libltdl-dev libgl-dev libpcre3-dev libssl-dev \
      libtool-bin libxml-parser-perl lzip make openssl p7zip-full patch perl \
      python3 python3-distutils python3-mako python3-pkg-resources python3-yaml \
      python-is-python3 ruby sed sqlite3 unzip wget xz-utils \
 && rm -rf /var/lib/apt/lists/*

# Only the parts of Qt that MPQDraft uses, and what they need: qtbase (which
# includes Qt Test), qtsvg for the icons, qttools for the translation tools,
# and qttranslations for Qt's own translations of standard buttons and dialogs.
# The downloads and build folders are removed afterwards, to keep the image small.
RUN git clone https://github.com/mxe/mxe.git /opt/mxe \
 && git -C /opt/mxe checkout "$MXE_COMMIT" \
 && make -C /opt/mxe MXE_TARGETS="$MXE_TARGET" MXE_USE_CCACHE= JOBS="${JOBS:-$(nproc)}" \
      qtbase qtsvg qttools qttranslations \
 && make -C /opt/mxe clean-junk \
 && rm -rf /opt/mxe/pkg /opt/mxe/.git

ENV PATH=/opt/mxe/usr/bin:$PATH
