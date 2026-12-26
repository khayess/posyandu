FROM gcc:13 AS build
WORKDIR /src
COPY main.cpp .
RUN g++ -std=c++11 -O2 -static-libstdc++ -static-libgcc main.cpp -o sipos -lcrypt

FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends libcrypt1 libstdc++6 && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/sipos /usr/local/bin/sipos
WORKDIR /data
ENV PORT=8080
EXPOSE 8080
CMD ["sipos"]