#!/bin/sh
# dpkg postinst and RPM %post. Never run another package transaction here.
set -eu
umask 022

base=https://paniterm.github.io/Paniterm
public_key=/opt/paniterm/paniterm.asc

exists() { [ -e "$1" ] || [ -L "$1" ]; }

case "${1:-}" in
    configure)
        repo=/etc/apt/sources.list.d/paniterm.list
        exists /etc/apt/sources.list.d/paniterm.sources && exit 0
        key=/etc/apt/keyrings/paniterm.asc
        config="deb [arch=amd64 signed-by=$key] $base/apt stable main"
        ;;
    [0-9]*)
        # Keep an existing repository, including a disabled or mirrored one.
        exists /etc/yum.repos.d/paniterm.repo && exit 0
        exists /etc/zypp/repos.d/paniterm.repo && exit 0
        if [ -d /etc/zypp/repos.d ] || [ -x /usr/bin/zypper ]; then
            repo=/etc/zypp/repos.d/paniterm.repo
            options=autorefresh=1
        else
            repo=/etc/yum.repos.d/paniterm.repo
            options='metadata_expire=300
auto_import_local_keys=1'
        fi
        # The package manager imports the local key when verifying the repo.
        key=/etc/pki/rpm-gpg/RPM-GPG-KEY-paniterm
        config="[paniterm]
name=Paniterm stable
baseurl=$base/rpm/\$basearch/
enabled=1
gpgcheck=1
repo_gpgcheck=1
gpgkey=file://$key
$options"
        ;;
    *) exit 0 ;;  # dpkg recovery actions
esac

exists "$repo" && exit 0
if exists "$key"; then
    if [ -L "$key" ] || [ ! -f "$key" ] || ! cmp -s "$public_key" "$key"; then
        echo "paniterm: keeping existing $key, skipping repository setup" >&2
        exit 0
    fi
else
    install -D -m 0644 "$public_key" "$key"
fi

# Publish only a complete configuration, after its signing key is in place.
mkdir -p "${repo%/*}"
tmp=$(mktemp "$repo.XXXXXX")
trap 'rm -f "$tmp"' EXIT
printf '%s\n' "$config" > "$tmp"
chmod 0644 "$tmp"
mv "$tmp" "$repo"
