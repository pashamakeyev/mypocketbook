FROM --platform=linux/amd64 ubuntu:22.04
RUN apt-get update && apt-get install -y --no-install-recommends make file python3 libc6-i386 lib32stdc++6 ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /src
CMD ["sh", "scripts/build-arm.sh"]
