#!/bin/bash
# Creates the build box and fetches .NET 10.0.16 with the PS5 patch. Usage: setup.sh <windows path of PS5-Dotnet's port folder>
set -euo pipefail; here=$(cd "$(dirname "$0")" && pwd); port=$1; W=/root/sts2; mkdir -p $W/{box,src,work,out,dl}
rsync -a --exclude /runtime "$port/" $W/src/; find $W/src -type f \( -name '*.sh' -o -name 'ps5-clang' \) -exec sed -i 's/\r$//' {} +
printf '#!/bin/sh\n# The runtime is edited in place in /work/runtime, so there is nothing to copy.\nexit 0\n' > $W/src/sync.sh
( [ -d $W/work/runtime/.git ] || { git -c core.autocrlf=false clone -q --depth 1 -b v10.0.16 -c advice.detachedHead=false https://github.com/dotnet/runtime.git $W/work/runtime
  sed 's/\r$//' $W/src/patches/dotnet-runtime-v10.0.16-ps5.patch > $W/dl/ps5.patch; git -C $W/work/runtime apply --whitespace=nowarn $W/dl/ps5.patch; }; echo "runtime ready: $(git -C $W/work/runtime status --porcelain | wc -l) changed files" ) & r=$!
if [ ! -x $W/box/usr/bin/env ]; then cd $W/dl; U=https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release; curl -fsSL $U/SHA256SUMS -o SUMS; f=$(grep -o 'ubuntu-base-24.04[.0-9]*-base-amd64.tar.gz' SUMS | sort -V | tail -1)
  curl -fsSL $U/$f -o $f; grep "$f" SUMS | sha256sum -c -; tar xzf $f -C $W/box; fi
if [ ! -d $W/box/opt/ps5-payload-sdk ]; then
bash "$here/box.sh" bash -ec 'apt-get update -qq; DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends clang lld llvm make cmake ninja-build git curl ca-certificates unzip file binutils python3 libicu-dev libkrb5-dev zlib1g-dev libssl-dev locales rsync xz-utils tzdata >/dev/null; locale-gen en_US.UTF-8 >/dev/null
curl -fsSL -o /tmp/sdk.zip https://github.com/ps5-payload-dev/sdk/releases/download/v0.45/ps5-payload-sdk.zip; echo "5fac64093d0e3e69f2584ce7935f24f703f622d9681f1495c85b9f00d1291a2c  /tmp/sdk.zip" | sha256sum -c -; unzip -q /tmp/sdk.zip -d /opt; rm /tmp/sdk.zip
mkdir -p /opt/ps5-icu/include /opt/ps5-wrap; cp -r /usr/include/unicode /opt/ps5-icu/include/; cp /src/build-env/ps5-clang /opt/ps5-wrap/; chmod +x /opt/ps5-wrap/ps5-clang; ln -sf ps5-clang /opt/ps5-wrap/ps5-clang++; git config --global --add safe.directory "*"'; fi
wait $r; bash "$here/box.sh" bash -c 'clang --version | head -1; /opt/ps5-wrap/ps5-clang --version | head -1; ls /opt/ps5-payload-sdk'; du -sh $W
