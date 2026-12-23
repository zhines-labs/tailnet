FROM clickable/amd64-ut24.04-1.x-amd64
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends sudo systemd-sysv iputils-ping iptables >/dev/null
RUN usermod -s /bin/bash phablet && mkdir -p /home/phablet && chown phablet /home/phablet && echo phablet:1234 | chpasswd && usermod -aG sudo phablet
