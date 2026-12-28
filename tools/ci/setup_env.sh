#!/usr/bin/env bash
#
# Copyright (c) 2026, RT-Thread Development Team
#
# SPDX-License-Identifier: Apache-2.0
#
# Prepare the Env layout used by the Ubuntu BSP build jobs.

set -euo pipefail

clone_with_retry() {
    local url=$1 dest=$2 attempt
    local max_attempts=4

    for ((attempt = 1; attempt <= max_attempts; attempt++)); do
        if timeout -k 10s 120s git clone --depth 1 -- "$url" "$stage/$dest"; then
            return 0
        fi

        # A timeout can leave an incomplete checkout in the staging directory.
        rm -rf -- "${stage:?}/${dest:?}"
        if ((attempt < max_attempts)); then
            echo "::warning::Failed to clone $dest (attempt $attempt/$max_attempts), retrying"
            sleep "$((1 << attempt))"
        fi
    done

    echo "::error::Failed to clone $dest after $max_attempts attempts"
    return 1
}

# Publish the complete layout only after all three checkouts succeed.
if [[ -e "$HOME/.env" || -L "$HOME/.env" ]]; then
    echo "::error::Refusing to overwrite an existing ~/.env"
    exit 1
fi

stage=$(mktemp -d "$HOME/.env-ci.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
mkdir -p "$stage"/{local_pkgs,packages,tools}

clone_with_retry "${RTT_PACKAGE_URL:-https://github.com/RT-Thread/packages.git}" packages/packages
clone_with_retry https://github.com/RT-Thread/sdk.git packages/sdk
clone_with_retry https://github.com/RT-Thread/env.git tools/scripts
cat > "$stage/packages/Kconfig" <<'EOF'
source "$PKGS_DIR/packages/Kconfig"
EOF

# Preserve the build job's Python and tool paths when it sources env.sh.
printf 'export PATH=%q\n' "$HOME/.env/tools/scripts:$PATH" > "$stage/env.sh"

if [[ ! -s "$stage/packages/packages/Kconfig" || ! -s "$stage/packages/sdk/Kconfig" ||
      ! -x "$stage/tools/scripts/pkgs" || ! -s "$stage/tools/scripts/env.py" ]]; then
    echo "::error::Incomplete Env checkout, check the package indexes and pkgs command"
    exit 1
fi

mv -T "$stage" "$HOME/.env"
