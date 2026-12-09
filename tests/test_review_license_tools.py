"""리뷰어 라이선스 도구의 서명·검증 왕복 시험. 키체인과 운영 비밀키를 쓰지 않는다."""
import base64
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).parents[1]
spec = importlib.util.spec_from_file_location("review_license", ROOT / "tools/license/review_license.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
NOW = 1_800_000_000


class ReviewLicenseTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # 시험 전용 키는 메모리에서만 만든다.
        cls.private = module.generate_private_key()
        cls.record = {"kid": "dreamscapes-test", "publicKey": module.b64url(module.public_key_from_private(cls.private))}

    def issue(self, **overrides):
        payload = module.review_payload("reviewer-01", NOW + 86400, NOW)
        payload.update(overrides)
        return module.encode_token(payload, self.record["kid"], self.private)

    def test_round_trip_marks_review_and_reviewer(self):
        payload = module.decode_and_verify(self.issue(), self.record, NOW)
        self.assertEqual(payload["purpose"], "review")
        self.assertEqual(payload["reviewer"], "reviewer-01")
        self.assertEqual(payload["productId"], "dreamscapes")

    def test_header_uses_distinct_type(self):
        header = json.loads(module.b64url_decode(self.issue().split(".")[0]))
        self.assertEqual(header["typ"], "DREAMSCAPES-REVIEW-LICENSE")
        self.assertNotEqual(header["typ"], "IISACC-ACCOUNT-LICENSES")

    def test_rejects_tampering_expiry_and_foreign_keys(self):
        token = self.issue()
        head, body, signature = token.split(".")
        forged = json.loads(module.b64url_decode(body)); forged["reviewer"] = "someone-else"
        with self.assertRaises(ValueError):
            module.decode_and_verify(f"{head}.{module.b64url(json.dumps(forged).encode())}.{signature}", self.record, NOW)
        with self.assertRaises(ValueError):
            module.decode_and_verify(token, self.record, NOW + 2 * 86400)
        other = {"kid": self.record["kid"], "publicKey": module.b64url(module.public_key_from_private(module.generate_private_key()))}
        with self.assertRaises(ValueError):
            module.decode_and_verify(token, other, NOW)
        with self.assertRaises(ValueError):
            module.decode_and_verify(self.issue(purpose="sale"), self.record, NOW)

    @unittest.skipUnless(shutil.which("openssl"), "openssl 없음")
    def test_signature_verifies_with_openssl(self):
        # 시험 키의 공개 자료만 build/ 아래 임시 파일로 쓴다.
        head, body, signature = self.issue().split(".")
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
            folder = Path(directory)
            spki = bytes.fromhex("302a300506032b6570032100") + module.b64url_decode(self.record["publicKey"])
            (folder / "public.der").write_bytes(spki)
            (folder / "message").write_bytes(f"{head}.{body}".encode())
            (folder / "signature").write_bytes(module.b64url_decode(signature))
            result = subprocess.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER",
                                     "-inkey", folder / "public.der", "-in", folder / "message",
                                     "-sigfile", folder / "signature"], capture_output=True, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_reviewer_identifier_rejects_email(self):
        with self.assertRaises(ValueError):
            module.review_payload("reviewer@example.com", NOW + 1, NOW)

    def test_committed_trust_record_is_public_ed25519_only(self):
        record = module.trust_record()
        self.assertEqual(set(record), {"kid", "algorithm", "publicKey", "keychainService", "createdAt"})
        self.assertEqual(len(module.b64url_decode(record["publicKey"])), 32)
        self.assertNotEqual(record["publicKey"], self.record["publicKey"])
        header = (ROOT / "src/App/Generation/DreamscapesReviewLicenseKey.h").read_text(encoding="utf-8")
        raw = module.b64url_decode(record["publicKey"])
        self.assertIn("".join(f"\\x{byte:02x}" for byte in raw), header)
        self.assertIn(f'"{record["kid"]}"', header)


if __name__ == "__main__":
    unittest.main()
