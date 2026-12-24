#!/usr/bin/env bash
# Ключ подписи для сборки APK на GitHub (.github/workflows/pipboy-apk.yml).
#
#   signing_key.sh prepare   ключ из секрета PIPBOY_KEYSTORE (base64), а если
#                            секрета нет, то временный ключ из кэша GitHub;
#                            путь к нему пишется в os/android/debug-keystore.properties
#   signing_key.sh check APK готовый APK подписан именно этим ключом
#
# Путь к ключу указан явно: на машинах GitHub задан XDG_CONFIG_HOME, и Gradle
# ищет ключ в ~/.config/.android, а не в ~/.android. Не найдя, он молча делал
# новый, и каждый APK выходил с другой подписью.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
KEYSTORE="$HOME/.android/debug.keystore"
PASSWORD=android
ALIAS=androiddebugkey

fingerprint() {
    keytool -exportcert -keystore "$KEYSTORE" -storepass "$PASSWORD" -alias "$ALIAS" 2>/dev/null | sha256sum | cut -d' ' -f1
}

case "${1:-}" in
prepare)
    mkdir -p "$(dirname "$KEYSTORE")"
    if [ -n "${PIPBOY_KEYSTORE:-}" ]; then
        printf '%s' "$PIPBOY_KEYSTORE" | tr -d '[:space:]' | base64 -d > "$KEYSTORE" || {
            echo "::error::Секрет PIPBOY_KEYSTORE вставлен не целиком: это не base64."
            exit 1
        }
        echo "Ключ подписи: из секрета PIPBOY_KEYSTORE."
    else
        echo "::warning::Секрета PIPBOY_KEYSTORE нет, APK подписан временным ключом из кэша GitHub."
        if [ ! -f "$KEYSTORE" ]; then
            keytool -genkeypair -keystore "$KEYSTORE" -storepass "$PASSWORD" -keypass "$PASSWORD" \
                -alias "$ALIAS" -keyalg RSA -keysize 2048 -validity 10950 -dname "CN=Android Debug,O=Android,C=US"
        fi
    fi
    if ! keytool -list -keystore "$KEYSTORE" -storepass "$PASSWORD" -alias "$ALIAS" > /dev/null 2>&1; then
        echo "::error::Ключ подписи не открывается. Если он из секрета PIPBOY_KEYSTORE, вставить секрет заново целиком."
        exit 1
    fi
    cat > "$ROOT/os/android/debug-keystore.properties" <<EOF
storeFile=$KEYSTORE
storePassword=$PASSWORD
keyAlias=$ALIAS
keyPassword=$PASSWORD
EOF
    ;;
check)
    apksigner=$(ls -d "$ANDROID_HOME"/build-tools/*/apksigner | sort -V | tail -1)
    want=$(fingerprint)
    got=$("$apksigner" verify --print-certs "$2" | sed -n 's/.*certificate SHA-256 digest: //p' | head -1)
    echo "Подпись APK (SHA-256): $got"
    if [ -z "$got" ] || [ "$got" != "$want" ]; then
        echo "::error::APK подписан другим ключом (нужен $want), поверх старого он не встанет."
        exit 1
    fi
    ;;
*)
    echo "usage: $0 prepare | check APK" >&2
    exit 2
    ;;
esac
