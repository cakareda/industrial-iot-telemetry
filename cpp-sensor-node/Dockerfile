FROM debian:bookworm-slim AS build

RUN apt-get update && apt-get install -y --no-install-recommends \
    cmake make g++ libssl-dev libpaho-mqtt-dev libpaho-mqttpp-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .
RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build

FROM debian:bookworm-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
    libpaho-mqtt1.3 libpaho-mqttpp3-1 \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /src/build/sensor_node /usr/local/bin/sensor_node

CMD ["sensor_node"]
