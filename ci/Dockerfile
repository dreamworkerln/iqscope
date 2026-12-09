ARG BASE_IMAGE=catthehacker/ubuntu@sha256:c58e2b364da03b0c804c7d660f2ecbedf2f221a382b9baa0b344b0144780ff43
FROM ${BASE_IMAGE}

COPY ci/install_dependencies.sh /tmp/iqscope-image/ci/
COPY scripts/apt-packages.txt scripts/bootstrap.sh /tmp/iqscope-image/scripts/
RUN sed -i -e 's|http://archive.ubuntu.com/ubuntu|https://archive.ubuntu.com/ubuntu|g' \
        -e 's|http://security.ubuntu.com/ubuntu|https://security.ubuntu.com/ubuntu|g' \
        /etc/apt/sources.list.d/ubuntu.sources \
    && printf '%s\n' 'Acquire::Retries "3";' 'Acquire::https::Timeout "45";' \
        > /etc/apt/apt.conf.d/99-iqscope-build \
    && GITHUB_PATH=/tmp/iqscope-image/github-path RUNNER_TEMP=/opt \
        bash /tmp/iqscope-image/ci/install_dependencies.sh \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/* /tmp/iqscope-image /etc/apt/apt.conf.d/99-iqscope-build

ENV PATH="/opt/iqscope-ci-venv/bin:${PATH}"

# Clang's TSan runtime is packaged separately on Ubuntu.
RUN apt-get -o Acquire::Retries=3 -o Acquire::https::Timeout=45 update \
    && DEBIAN_FRONTEND=noninteractive apt-get -o Acquire::Retries=3 \
        -o Acquire::https::Timeout=45 install -y --no-install-recommends libclang-rt-18-dev \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/*
