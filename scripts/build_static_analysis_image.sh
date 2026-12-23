#!/usr/bin/env bash
set -euo pipefail

repo_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
case "$#:${1:-}" in
    0:) base_image=iqscope-ci:2; output_image=iqscope-ci:analysis; target=analysis ;;
    1:--ci-v3) base_image=iqscope-ci:base-v3; output_image=iqscope-ci:3; target=ci-toolchain ;;
    *) printf 'Usage: %s [--ci-v3]\n' "$0" >&2; exit 2 ;;
esac
context=$(mktemp -d)
trap 'rm -rf -- "$context"' EXIT

cp "$repo_dir/ci/Dockerfile.static-analysis" "$context/Dockerfile"
cp "$repo_dir/ci/static-analysis-requirements.txt" "$context/requirements.txt"
proxy_names=(http_proxy https_proxy ftp_proxy all_proxy HTTP_PROXY HTTPS_PROXY FTP_PROXY ALL_PROXY)
proxy_configured=false
for name in "${proxy_names[@]}"; do
    if [[ -v $name && -n ${!name} ]]; then
        proxy_configured=true
        break
    fi
done

route_state="$repo_dir/build/analysis-network-route"
route=direct
if [[ $proxy_configured == true ]]; then
    route=proxy
    if [[ -r $route_state ]] && IFS= read -r saved_route < "$route_state"; then
        case "$saved_route" in
            direct|proxy) route=$saved_route ;;
        esac
    fi
fi

download_archive() (
    if [[ $1 == direct ]]; then
        unset "${proxy_names[@]}"
    fi
    curl --fail --location --silent --show-error --connect-timeout 10 --write-out '%{http_connect}' \
        https://codeload.github.com/cppcheck-opensource/cppcheck/tar.gz/refs/tags/2.23.0 \
        -o "$context/cppcheck-2.23.0.tar.gz"
)

code=0
proxy_status=$(download_archive "$route") || code=$?
if ((code != 0)); then
    if [[ $proxy_configured != true || ( $proxy_status != 000 && $proxy_status != 200 ) ]]; then
        exit "$code"
    fi
    case "$code" in
        5|6|7|28|52|55|56)
            if [[ $route == proxy ]]; then
                route=direct
            else
                route=proxy
            fi
            printf 'Network connection failed. Retrying via %s route.\n' "$route" >&2
            download_archive "$route" >/dev/null
            ;;
        *) exit "$code" ;;
    esac
fi

if [[ $route == direct ]]; then
    unset "${proxy_names[@]}"
fi

mkdir "$context/clang-packages"
while read -r checksum url; do
    filename=${url##*/}
    curl --fail --location --silent --show-error --retry 2 \
        "$url" -o "$context/clang-packages/$filename"
    printf '%s  %s\n' "$checksum" "$filename" >> "$context/clang-packages/SHA256SUMS"
done < "$repo_dir/ci/static-analysis-clang-packages.txt"

proxy_args=()
network_args=()
for name in "${proxy_names[@]}" no_proxy NO_PROXY; do
    if [[ ! -v $name || -z ${!name} ]]; then
        # Keep Docker client defaults from selecting a proxy absent from this route.
        proxy_args+=(--build-arg "$name=")
        continue
    fi
    proxy_args+=(--build-arg "$name")
    if [[ $name == NO_PROXY || $name == no_proxy ]]; then
        continue
    fi

    proxy_address=${!name}
    proxy_address=${proxy_address#*://}
    proxy_address=${proxy_address%%/*}
    proxy_address=${proxy_address##*@}
    case "$proxy_address" in
        localhost|localhost:*|127.0.0.1|127.0.0.1:*|\[::1\]|\[::1\]:*)
            # A loopback proxy is reachable only from the host network.
            network_args=(--network=host)
            ;;
    esac
done

if [[ $target == ci-toolchain ]]; then
    docker build --pull=false "${network_args[@]}" "${proxy_args[@]}" \
        --file "$repo_dir/ci/Dockerfile" --tag "$base_image" "$repo_dir"
fi

jobs=$(bash "$repo_dir/ci/parallel_jobs.sh")
docker build --pull=false "${network_args[@]}" "${proxy_args[@]}" \
    --build-arg "ANALYSIS_BASE_IMAGE=$base_image" \
    --build-arg "CPPCHECK_BUILD_JOBS=$jobs" \
    --target "$target" --tag "$output_image" "$context"

# Remember only a route that completed the build. Publish the preference atomically.
if mkdir -p "${route_state%/*}" && route_tmp=$(mktemp "$route_state.XXXXXX"); then
    if ! (printf '%s\n' "$route" > "$route_tmp" && mv -f -- "$route_tmp" "$route_state"); then
        rm -f -- "$route_tmp"
    fi
fi
