#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2027 Ihor Martseniuk and Silent Softphone Free contributors
# SPDX-License-Identifier: GPL-3.0-or-later
# Creates the key that signs the Android releases and stores it, with its password, in the
# repository secrets that .github/workflows/build.yml reads.
#
#   tools/create_android_key.sh [key-file]
#
# Needs OpenSSL and the GitHub CLI, signed in to an account that can change the secrets.
# If the key file exists, it is used instead of a new one, for example to set the secrets again.
#
# Android installs an update only if it has the same signature as the installed app, so a lost
# key or password can't be replaced: keep a copy of both outside this computer.
set -euo pipefail

KEY="${1:-$HOME/Documents/Silent Softphone Free key/android-release.p12}"
SECRET_KEY=ANDROID_KEYSTORE_BASE64
SECRET_PASSWORD=ANDROID_KEYSTORE_PASSWORD

fail() { echo "error: $*" >&2; exit 1; }

# ask <prompt>: reads a password without showing it.
ask() { IFS= read -rsp "$1" REPLY || fail "no password given"; echo; }

command -v openssl >/dev/null || fail "OpenSSL is missing"
command -v gh >/dev/null || fail "the GitHub CLI (gh) is missing"
case "$KEY" in /*|[A-Za-z]:*) ;; *) KEY="$PWD/$KEY" ;; esac
cd "$(dirname "${BASH_SOURCE[0]}")/.."
repository="$(gh repo view --json nameWithOwner --jq .nameWithOwner)" || fail "gh can't open the repository"
secrets="$(gh secret list --repo "$repository" --json name --jq '.[].name')" || fail "gh can't read the secrets"

shown="$KEY" # as Windows spells it, if this is Git Bash
if command -v cygpath >/dev/null; then shown="$(cygpath -w "$KEY")"; fi

echo "Repository: $repository"
echo "Key file:   $shown"
echo
if [ -f "$KEY" ]; then
    ask "The key file exists. Its password: "
    export KEY_PASSWORD="$REPLY"
else
    if grep -qx "$SECRET_KEY" <<< "$secrets"; then
        fail "the repository already has a key. A new one would stop updates of the installed app;
       give the path of the existing key file instead"
    fi
    echo "Choose a password for the new key: 12 characters or more, Latin letters, digits and signs."
    ask "Password: "
    export KEY_PASSWORD="$REPLY"
    [ "${#KEY_PASSWORD}" -ge 12 ] || fail "the password is shorter than 12 characters"
    # Other characters could be encoded differently here and on the build machine.
    if LC_ALL=C grep -q '[^!-~]' <<< "$KEY_PASSWORD"; then
        fail "the password contains a space or a character that isn't Latin"
    fi
    ask "Again:    "
    [ "$REPLY" = "$KEY_PASSWORD" ] || fail "the passwords differ"

    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    printf '[req]\nprompt = no\ndistinguished_name = name\n[name]\nCN = Silent Softphone Free\n' > "$work/req.cnf"
    echo "Creating the key..."
    openssl req -x509 -newkey rsa:4096 -sha256 -days 10950 -config "$work/req.cnf" \
        -keyout "$work/key.pem" -out "$work/cert.pem" -passout env:KEY_PASSWORD 2> "$work/log" \
        || { cat "$work/log" >&2; fail "OpenSSL could not create the key"; }
    openssl pkcs12 -export -name release -inkey "$work/key.pem" -in "$work/cert.pem" \
        -out "$work/key.p12" -passin env:KEY_PASSWORD -passout env:KEY_PASSWORD
    mkdir -p "$(dirname "$KEY")"
    cp "$work/key.p12" "$KEY"
fi

certificate="$(openssl pkcs12 -in "$KEY" -clcerts -nokeys -passin env:KEY_PASSWORD 2>/dev/null)" \
    || fail "the key file can't be opened with this password"
fingerprint="$(openssl x509 -noout -fingerprint -sha256 <<< "$certificate")"

openssl base64 -A -in "$KEY" | gh secret set "$SECRET_KEY" --repo "$repository"
printf %s "$KEY_PASSWORD" | gh secret set "$SECRET_PASSWORD" --repo "$repository"

echo
echo "Done. The releases of $repository are signed with this key:"
echo "  ${fingerprint#*=}"
echo
echo "Now copy the key file and its password to a safe place outside this computer."
echo "GitHub never shows them again, and without them the app can't be updated:"
echo "  $shown"
