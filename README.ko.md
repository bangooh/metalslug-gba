# Metal Slug GBA 0.9.0 — 원본 파일 기반 로컬 빌더

[![Metal Slug GBA 소개 영상 — 클릭하여 YouTube에서 보기](https://i.ytimg.com/vi/mw27wIs_3OQ/hqdefault.jpg)](https://youtu.be/mw27wIs_3OQ)

Bangoo의 비공식 GBA 팬 포트입니다. 현재 가능한 복구 빌드와 외부 저장소가 필요한 원본 추출 빌드를 아래에 구분해 안내합니다.

원본 ROM·BIOS·완성된 원작 그래픽·음원·GBA ROM은 이 저장소에 포함하지 않습니다. 과거 개발 이력이 없는 별도 공개 저장소이며, 복원된 파일은 사용자 컴퓨터에서만 생성됩니다.

## 현재 가능한 클린 컴파일

기존 원본 추출 경로가 의존하는 `correo415415/mslug-decompiled` 저장소가 현재 404를 반환합니다. 따라서 **이 저장소와 `mslug.zip`·`neogeo.zip`만으로는 원본 추출 빌드를 완료할 수 없습니다.** 지정 커밋의 별도 보관본이 필요합니다.

대신 별도로 보관한 **MetalSlug-GBA-0.9.0-Offline-Source.zip**을 지정하면, 복구된 변환 데이터를 사용하여 현재 Git 소스를 새 폴더에서 처음부터 컴파일할 수 있습니다. 필요한 ZIP의 SHA-256은 `5659414a7b61915fa047e9cb787e2095f0d6e65d495a30d098a06eb1ac7e63f1`입니다. 수정 전 복구 ZIP은 사용할 수 없습니다.

이 묶음에는 게임 에셋이 포함되어 공개 저장소에 배포하지 않습니다. 복구 묶음이나 원본 디컴파일 저장소 보관본이 없는 사용자는 현재 전체 빌드를 진행할 수 없습니다. **이 경로는 변환 데이터 기반 클린 컴파일이며, 원본 ROM 재추출 경로를 복원한 것은 아닙니다.**

Python 3.12, Pillow, numpy, GNU Arm Embedded GCC 14.2.Rel1을 설치한 뒤 실행합니다. Linux x86-64에서 검증했으며 Windows는 WSL을 이용할 수 있습니다.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install Pillow numpy
python3 build_recovered.py \
  --recovery-pack /path/to/MetalSlug-GBA-0.9.0-Offline-Source.zip \
  --cc /path/to/arm-none-eabi-gcc \
  --verify-release
```

매번 새 임시 폴더에서 288개 소스를 모두 컴파일하며 기존 오브젝트 파일을 재사용하지 않습니다. ZIP에서는 `art/`와 `generated/`만 읽고, 게임 코드와 빌드 도구는 현재 Git 소스를 사용합니다. 외부 저장소 다운로드는 없습니다.

결과: `dist/metal-slug-gba-native-v0.9.0.gba`와 `dist/recovered-build.json`.
`--verify-release`는 기존 0.9.0과 SHA-256이 다르면 실패합니다. 게임 코드를 의도적으로 수정할 때는 이 옵션을 빼세요.

링크용 빌드 식별값은 검증된 복구 입력 해시에만 원본 값을 적용합니다. 입력 소스·헤더·에셋이 바뀌면 새 식별값을 사용합니다. 자세한 내용은 [REBUILD.md](REBUILD.md)에 있습니다.

## 기존 원본 추출 경로: 필요한 원본 파일

**`mslug.zip`(네오지오 메탈슬러그 1)**과 **`neogeo.zip`(네오지오 BIOS)**을 준비하고, 각각의 로컬 경로를 `--rom`과 `--bios`에 지정하세요. 두 파일은 저장소에 포함하지 않습니다.

ZIP 크기·압축률·파일 순서·날짜는 달라도 됩니다. ZIP 전체 해시 대신 **압축 내부 파일**로 호환성을 확인합니다. 아래 CRC32는 파일 식별용이며, 빌더는 [assets/input-hashes.json](assets/input-hashes.json)에 기록된 정확한 파일명·크기·**SHA-256**을 검증합니다.

### 게임 ZIP: `mslug.zip`

아래 9개는 표준 Metal Slug - Super Vehicle-001 게임 ROM 세트와 일치합니다.

| ZIP 내부 파일명 | 크기(바이트) | CRC32 |
|---|---:|---|
| `201-p1.bin` | 2,097,152 | `08d8daa5` |
| `201-m1.bin` | 131,072 | `c28b3253` |
| `201-v1.bin` | 4,194,304 | `23d22ed1` |
| `201-v2.bin` | 4,194,304 | `472cf9db` |
| `201-s1.bin` | 131,072 | `2f55958d` |
| `201-c1.bin` | 4,194,304 | `72813676` |
| `201-c2.bin` | 4,194,304 | `96f62574` |
| `201-c3.bin` | 4,194,304 | `5121456a` |
| `201-c4.bin` | 4,194,304 | `f4ad59a3` |

현재 저장소 빌더는 위의 `.bin` 파일명과 대소문자를 요구합니다. 내용이 일치하는 파일이 `201-p1.p1`, `201-c1.c1` 같은 MAME 파일명이라면 각각 `201-p1.bin`, `201-c1.bin`으로 이름을 바꾸어 재압축하세요. 이름을 바꾸어도 내부 데이터와 요구 해시는 달라지지 않습니다. 필요한 각 파일명은 ZIP에 정확히 한 번만 있어야 합니다.

### BIOS ZIP: `neogeo.zip`

| ZIP 내부 파일명 | 크기(바이트) | CRC32 |
|---|---:|---|
| `sfix.sfix` | 131,072 | `c2ea0cfd` |
| `000-lo.lo` | 131,072 | `5a86cff2` |
| `neo-epo.bin` | 131,072 | `d27a71f1` |

BIOS 파일은 하위 폴더 없이 ZIP 최상위에 넣으세요. 다른 지역 BIOS나 UniBIOS만 들어 있는 ZIP으로는 부족하며, 위 목록 및 매니페스트의 SHA-256과 일치하는 파일이 필요합니다. 이외의 추가 파일은 허용합니다.

## 빌드

Linux, Python 3.12, Git, 호스트 GCC/G++, GNU Arm Embedded GCC 14.2.Rel1 환경에서 검증했습니다.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r requirements.txt
python3 build_rom.py --rom /경로/mslug.zip --bios /경로/neogeo.zip --cc /경로/arm-none-eabi-gcc
```

원본 ZIP 내부 파일의 이름·크기·SHA-256은 [입력 목록](assets/input-hashes.json)을 확인하세요. 저작권 자료의 다운로드 링크는 제공하지 않습니다. 최초 실행 시 고정된 버전의 upstream 소스를 내려받습니다. 수 GB의 여유 공간이 필요합니다.

결과는 `dist/metal-slug-gba-native-v0.9.0.gba`에 생성됩니다. 릴리즈 버전은 **0.9.0**입니다. 0.9.0 빌드 및 에셋 복원 검증을 완료했습니다. 링크 플레이에서는 두 기기 모두 같은 0.9.0 빌드를 사용하세요. 용량은 33,518,376바이트이며 SHA-256은 `51459b145f87e263ea4b77af3daf9e1bc41aaad7d77c6fd349fb554c98da4f9c`입니다. 이번 작업에서 별도의 실기 플레이 검증을 수행한 것은 아닙니다.

## 권리 표기

원작 게임과 캐릭터·그래픽·음악의 권리는 SNK 등을 포함한 해당 권리자에게 있습니다. GBA는 Nintendo의 상표이며 본 프로젝트는 비공식입니다. 직접 만든 작업과 원작 기반 수정 작업을 구별하며, 원본 파일을 요구하는 방식 자체가 모든 저작권 문제의 해소를 보장하지는 않습니다.

원작 데이터를 포함하지 않는 배포 구조로 변경했으며, 수정한 캐릭터·HUD·폰트는 원본 추출 결과에 변경 픽셀을 적용하여 보존합니다. 원작 비교 이미지와 완성된 편집 파일도 로컬에서만 복원합니다. [권리 고지](NOTICE.md), [제3자 고지](THIRD_PARTY_NOTICES.md), [자산 구성](ASSET_PROVENANCE.md), [상세 빌드 안내](REBUILD.md)를 참고하세요.

생성된 `art/`, `generated/`, `build/`, `dist/`와 ROM·BIOS를 공개 저장소·이슈·릴리스에 업로드하지 마세요.
