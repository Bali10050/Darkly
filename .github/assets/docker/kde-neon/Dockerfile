FROM ubuntu:noble
RUN apt-get update -y
ADD neon.sources /etc/apt/sources.list.d/
ADD neon-archive-keyring.asc /etc/apt/keyrings/
RUN echo 'debconf debconf/frontend select Noninteractive' | debconf-set-selections && \
    echo keyboard-configuration keyboard-configuration/layout select 'English (US)' | debconf-set-selections && \
    echo keyboard-configuration keyboard-configuration/layoutcode select 'us' | debconf-set-selections && \
    echo "resolvconf resolvconf/linkify-resolvconf boolean false" | debconf-set-selections && \
    apt-get update -y && \
    apt-get dist-upgrade -y  &&\
    apt-get install -y ubuntu-minimal ubuntu-standard