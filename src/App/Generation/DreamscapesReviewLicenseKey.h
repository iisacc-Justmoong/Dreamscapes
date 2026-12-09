#pragma once
// Dreamscapes 리뷰어 라이선스 토큰(typ "DREAMSCAPES-REVIEW-LICENSE")의 운영 검증 공개키.
// 공개키만 담는다. 서명 비밀키는 사용자 Mac의 macOS 키체인
// (서비스 com.iisacc.dreamscapes.license-signing, 계정은 kid)에만 있다.
// 기계 판독용 원본은 tools/license/dreamscapes-license-trust.json이며 두 값은 시험으로 대조한다.
// Society 계정 라이선스 응답(IISACC-ACCOUNT-LICENSES)의 신뢰 키 목록에는 넣지 않는다.
#include <string>

namespace dreamscapes::license {
struct ReviewTrustedKey final { std::string id, public_key; };
inline ReviewTrustedKey reviewTrustedKey() {
    return {"dreamscapes-2026-12", std::string("\x01\x41\xf0\x64\x6d\x51\x2e\x17\xcf\x8d\x31\x68\x77\x61\x04\xd5\xde\xed\xa7\x96\x20\xd0\x0e\x12\x3a\x86\xe6\x35\xa9\xc8\x42\x6f", 32)};
}
}
