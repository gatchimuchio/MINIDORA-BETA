FROM ubuntu:24.04 AS build

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update \
    && apt-get install -y --no-install-recommends \
       build-essential ca-certificates libcurl4-openssl-dev libicu-dev libjpeg-dev libsqlite3-dev pkg-config \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY c/build.sh /src/c/build.sh
COPY c/include/ /src/c/include/
COPY c/src/ /src/c/src/
COPY c/data/knowledge/ /src/c/data/knowledge/
COPY c/data/language/language-data-version.h /src/c/data/language/language-data-version.h
WORKDIR /src/c
RUN sh build.sh

FROM ubuntu:24.04 AS runtime

ENV DEBIAN_FRONTEND=noninteractive HOME=/tmp
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates libcurl4t64 libicu74 libjpeg-turbo8 libsqlite3-0 \
    && useradd --system --uid 10001 --create-home --home-dir /nonexistent --shell /usr/sbin/nologin minidora \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app/c/build
COPY --from=build --chown=10001:10001 /src/c/build/minidora /app/c/build/minidora
COPY --from=build --chown=10001:10001 /src/c/data/knowledge /app/c/data/knowledge
USER 10001:10001
EXPOSE 7860
ENTRYPOINT ["/app/c/build/minidora", "--preview", "7860", "--lang", "en"]
