# Build `docker build -f stuff/misc/Dockerfile . -t xyz/quake2`
# Run `docker run -v ~/.local/share/Portmanbeau:/quake2/.local/share/Portmanbeau -p 27910:27910/udp xyz/quake2`
FROM ubuntu:24.04 AS build

WORKDIR /quake2
RUN apt-get update
RUN apt-get install build-essential -y
COPY . .

RUN make server game

FROM ubuntu:24.04 AS runtime

EXPOSE 27910/udp

# Remove default ubuntu user
RUN userdel -r ubuntu

# Add the user UID:1000, GID:1000, home at /quake2
RUN groupadd -r quake2 -g 1000 && useradd -u 1000 -r -g quake2 -m -d /quake2 -s /sbin/nologin -c "quake2 user" quake2 && \
    chmod 755 /quake2

WORKDIR /quake2
COPY --from=build /quake2/release ./

# Specify the user to execute all commands below
USER quake2

RUN mkdir -p .local/share/Portmanbeau

VOLUME ["/quake2/.local/share/Portmanbeau"]
ENTRYPOINT ["./q2ded"]
CMD ["+exec", "server.cfg"]

