#!/usr/bin/env python3
"""Dreamscapes 리뷰어 라이선스 토큰 서명 도구.

서명 비밀키(Ed25519, PKCS#8 DER의 base64)는 사용자 Mac의 macOS 키체인
일반 암호 항목에만 둔다. 이 도구는 비밀키를 파일, 명령줄 인자, 표준 출력,
로그에 쓰지 않는다. 비밀키는 키체인에서 파이프로 읽어 이 프로세스 메모리에만
잠깐 두고, 서명은 같은 디렉터리의 ed25519.py로 메모리 안에서 한다.

하위 명령:
  create-key  키체인에 같은 항목이 없을 때만 새 키 쌍을 만들고 공개키만 출력한다.
  public-key  키체인의 비밀키에서 공개키를 계산해 출력하고 신뢰 기록과 대조한다.
  issue       리뷰용 토큰 하나를 서명해 표준 출력에 쓴다.
  verify      토큰을 신뢰 기록의 공개키로 검증하고 payload를 출력한다.

토큰 형식(세 부분 base64url, 점으로 구분):
  header  {"alg":"EdDSA","kid":<kid>,"typ":"DREAMSCAPES-REVIEW-LICENSE"}
  payload {"v":1,"iss":"https://iisacc.com","aud":"dreamscapes",
           "productId":"dreamscapes","purpose":"review","reviewer":<식별값>,
           "licenseId":<uuid>,"issuedAt":<유닉스 초>,"expiresAt":<유닉스 초>}
typ을 Society 계정 토큰(IISACC-ACCOUNT-LICENSES)과 다르게 두어 리뷰 토큰이
계정 라이선스 응답으로, 또는 그 반대로 받아들여지지 않게 한다.
"""
from __future__ import annotations

import argparse
import base64
import datetime as dt
import json
import re
import secrets
import subprocess
import sys
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed25519  # noqa: E402

SERVICE = "com.iisacc.dreamscapes.license-signing"
TOKEN_TYPE = "DREAMSCAPES-REVIEW-LICENSE"
ISSUER = "https://iisacc.com"
AUDIENCE = "dreamscapes"
PRODUCT = "dreamscapes"
TRUST_RECORD = Path(__file__).with_name("dreamscapes-license-trust.json")
IDENTIFIER = re.compile(r"\A[a-z][a-z0-9_-]{0,63}\Z")


def b64url(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode("ascii")


def b64url_decode(text: str) -> bytes:
    if not re.fullmatch(r"[A-Za-z0-9_-]+", text):
        raise ValueError("base64url 형식이 아니다")
    raw = base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))
    if b64url(raw) != text:
        raise ValueError("정규 base64url이 아니다")
    return raw


def trust_record(path: Path = TRUST_RECORD) -> dict:
    record = json.loads(path.read_text(encoding="utf-8"))
    key = b64url_decode(record["publicKey"])
    if len(key) != 32 or not IDENTIFIER.match(record["kid"]):
        raise ValueError("신뢰 기록이 올바르지 않다")
    return record


PKCS8_PREFIX = bytes.fromhex("302e020100300506032b657004220420")


def seed_from_pkcs8(private_der: bytes) -> bytes:
    if len(private_der) != 48 or not private_der.startswith(PKCS8_PREFIX):
        raise ValueError("Ed25519 PKCS#8 비밀키 형식이 아니다")
    return private_der[16:]


def public_key_from_private(private_der: bytes) -> bytes:
    return ed25519.public_key(seed_from_pkcs8(private_der))


def sign(message: bytes, private_der: bytes) -> bytes:
    return ed25519.sign(seed_from_pkcs8(private_der), message)


def verify_signature(message: bytes, signature: bytes, public_key: bytes) -> bool:
    return ed25519.verify(public_key, message, signature)


def keychain_has_item(kid: str) -> bool:
    result = subprocess.run(["security", "find-generic-password", "-s", SERVICE, "-a", kid],
                            capture_output=True, check=False)
    return result.returncode == 0


def keychain_read(kid: str) -> bytes:
    # -w는 비밀값만 표준 출력으로 내보낸다. 이 출력은 파이프로만 받는다.
    result = subprocess.run(["security", "find-generic-password", "-s", SERVICE, "-a", kid, "-w"],
                            capture_output=True, check=False)
    if result.returncode != 0:
        raise RuntimeError(f"키체인 항목을 읽지 못했다(종료 코드 {result.returncode}). 항목: {SERVICE} / {kid}")
    return base64.b64decode(result.stdout.strip(), validate=True)


def keychain_store(kid: str, private_der: bytes) -> None:
    # security -i는 명령을 표준 입력에서 읽는다. 비밀값이 프로세스 인자 목록에 나타나지 않는다.
    secret = base64.b64encode(private_der).decode("ascii")
    label = f"Dreamscapes license signing key ({kid})"
    command = (f'add-generic-password -s "{SERVICE}" -a "{kid}" -l "{label}" '
               f'-D "Ed25519 PKCS#8 DER base64" -w "{secret}"\n')
    result = subprocess.run(["security", "-i"], input=command.encode("ascii"), capture_output=True, check=False)
    del command, secret
    if result.returncode != 0 or not keychain_has_item(kid):
        raise RuntimeError(f"키체인 저장에 실패했다(종료 코드 {result.returncode}).")


def generate_private_key() -> bytes:
    return PKCS8_PREFIX + secrets.token_bytes(32)


def encode_token(payload: dict, kid: str, private_der: bytes) -> str:
    header = {"alg": "EdDSA", "kid": kid, "typ": TOKEN_TYPE}
    parts = [b64url(json.dumps(value, separators=(",", ":"), ensure_ascii=False).encode("utf-8"))
             for value in (header, payload)]
    signing_input = ".".join(parts).encode("ascii")
    return f"{parts[0]}.{parts[1]}.{b64url(sign(signing_input, private_der))}"


def review_payload(reviewer: str, expires_at: int, now: int, license_id: str | None = None) -> dict:
    if not IDENTIFIER.match(reviewer):
        raise ValueError("리뷰어 식별값은 소문자로 시작하는 a-z, 0-9, _, - 1~64자여야 한다(이메일 금지)")
    if expires_at <= now:
        raise ValueError("만료 시각이 발급 시각보다 뒤여야 한다")
    return {"v": 1, "iss": ISSUER, "aud": AUDIENCE, "productId": PRODUCT, "purpose": "review",
            "reviewer": reviewer, "licenseId": license_id or str(uuid.uuid4()),
            "issuedAt": now, "expiresAt": expires_at}


def decode_and_verify(token: str, record: dict, now: int) -> dict:
    parts = token.strip().split(".")
    if len(parts) != 3:
        raise ValueError("토큰은 세 부분이어야 한다")
    header = json.loads(b64url_decode(parts[0]))
    if header != {"alg": "EdDSA", "kid": record["kid"], "typ": TOKEN_TYPE}:
        raise ValueError("헤더가 신뢰 기록과 맞지 않는다")
    signature = b64url_decode(parts[2])
    if len(signature) != 64 or not verify_signature(f"{parts[0]}.{parts[1]}".encode("ascii"), signature,
                                                    b64url_decode(record["publicKey"])):
        raise ValueError("서명이 올바르지 않다")
    payload = json.loads(b64url_decode(parts[1]))
    expected = {"v": 1, "iss": ISSUER, "aud": AUDIENCE, "productId": PRODUCT, "purpose": "review"}
    if any(payload.get(key) != value for key, value in expected.items()):
        raise ValueError("payload 고정 필드가 맞지 않는다")
    if not IDENTIFIER.match(str(payload.get("reviewer", ""))):
        raise ValueError("리뷰어 식별값이 올바르지 않다")
    issued, expires = payload.get("issuedAt"), payload.get("expiresAt")
    if not (type(issued) is int and type(expires) is int and issued <= now + 60 and expires > now
            and expires > issued):
        raise ValueError("유효 기간 밖이다")
    return payload


def parse_expiry(text: str) -> int:
    day = dt.date.fromisoformat(text)
    # 만료일 하루 끝(KST 23:59:59)까지 유효하게 한다.
    kst = dt.timezone(dt.timedelta(hours=9))
    return int(dt.datetime.combine(day, dt.time(23, 59, 59), kst).timestamp())


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)
    create = sub.add_parser("create-key")
    create.add_argument("--kid", required=True)
    sub.add_parser("public-key")
    issue = sub.add_parser("issue")
    issue.add_argument("--reviewer", required=True)
    issue.add_argument("--expires-on", required=True, help="YYYY-MM-DD, 그날 23:59:59 KST까지 유효")
    verify = sub.add_parser("verify")
    verify.add_argument("token", nargs="?", help="생략하면 표준 입력에서 읽는다")
    args = parser.parse_args(argv)
    now = int(dt.datetime.now(dt.timezone.utc).timestamp())

    if args.command == "create-key":
        if not IDENTIFIER.match(args.kid):
            raise SystemExit("kid 형식이 올바르지 않다")
        if keychain_has_item(args.kid):
            raise SystemExit(f"키체인에 이미 {SERVICE} / {args.kid} 항목이 있다. 덮어쓰지 않고 멈춘다.")
        private_der = generate_private_key()
        public_key = public_key_from_private(private_der)
        keychain_store(args.kid, private_der)
        if public_key_from_private(keychain_read(args.kid)) != public_key:
            raise SystemExit("키체인에 저장한 키를 다시 읽어 대조하지 못했다")
        del private_der
        print(json.dumps({"kid": args.kid, "algorithm": "Ed25519", "publicKey": b64url(public_key)},
                         ensure_ascii=False))
        return 0

    record = trust_record()
    if args.command == "public-key":
        public_key = b64url(public_key_from_private(keychain_read(record["kid"])))
        print(json.dumps({"kid": record["kid"], "publicKey": public_key,
                          "matchesTrustRecord": public_key == record["publicKey"]}, ensure_ascii=False))
        return 0 if public_key == record["publicKey"] else 1
    if args.command == "issue":
        private_der = keychain_read(record["kid"])
        if b64url(public_key_from_private(private_der)) != record["publicKey"]:
            raise SystemExit("키체인 키가 저장소의 신뢰 기록과 맞지 않는다")
        payload = review_payload(args.reviewer, parse_expiry(args.expires_on), now)
        print(encode_token(payload, record["kid"], private_der))
        return 0
    token = args.token or sys.stdin.read()
    print(json.dumps(decode_and_verify(token, record, now), ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
