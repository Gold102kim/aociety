"""Optional on-device signal extraction for ``/emotion/analyze``.

Heavy dependencies (OpenCV, MediaPipe, ONNX Runtime, sherpa-onnx) are imported
lazily and every failure degrades to "no signal", matching the previous inline
behaviour. Models are now loaded once per process instead of once per frame.
"""

from __future__ import annotations

import base64
from functools import cache
from pathlib import Path
from typing import Any

MODELS_DIR = Path(__file__).resolve().parent.parent / "models"
FERPLUS_MODEL = MODELS_DIR / "ferplus" / "emotion-ferplus-8.onnx"
ASR_MODEL_DIR = MODELS_DIR / "asr" / "sherpa" / "sherpa-onnx-paraformer-zh-small-2024-03-09"
FERPLUS_LABELS = ["neutral", "happiness", "surprise", "sadness", "anger", "disgust", "fear", "contempt"]


@cache
def _ferplus_session() -> Any:
    import onnxruntime as ort

    return ort.InferenceSession(str(FERPLUS_MODEL))


@cache
def _asr_recognizer() -> Any:
    import sherpa_onnx

    return sherpa_onnx.OfflineRecognizer(
        decoder=sherpa_onnx.OfflineParaformerDecoderConfig(),
        model=sherpa_onnx.OfflineModelConfig(
            paraformer=sherpa_onnx.OfflineParaformerModelConfig(str(ASR_MODEL_DIR / "model.int8.onnx")),
            tokens=str(ASR_MODEL_DIR / "tokens.txt"),
            num_threads=2,
        ),
    )


def local_expression(image_base64: str) -> tuple[bool, str, float]:
    """Return ``(face_present, label, confidence)``; neutral/0.5 when unknown."""
    label, conf, face_present = "neutral", 0.5, False
    if not image_base64:
        return face_present, label, conf
    try:
        import cv2
        import mediapipe as mp
        import numpy as np

        img = cv2.imdecode(np.frombuffer(base64.b64decode(image_base64), np.uint8), cv2.IMREAD_COLOR)
        rgb = cv2.cvtColor(img, cv2.COLOR_BGR2RGB)
        gray = cv2.cvtColor(img, cv2.COLOR_BGR2GRAY)
        with mp.solutions.face_mesh.FaceMesh(
            max_num_faces=1, refine_landmarks=True, min_detection_confidence=0.5
        ) as face_mesh:
            results = face_mesh.process(rgb)
            face_present = results is not None and results.multi_face_landmarks is not None
        if face_present and FERPLUS_MODEL.exists():
            try:
                session = _ferplus_session()
                input_name = session.get_inputs()[0].name
                cascade = cv2.CascadeClassifier(cv2.data.haarcascades + "haarcascade_frontalface_default.xml")
                for fx, fy, fw, fh in cascade.detectMultiScale(gray, 1.1, 5):
                    roi = cv2.resize(gray[fy : fy + fh, fx : fx + fw], (64, 64))
                    tensor = (roi.astype(np.float32) / 255.0)[np.newaxis, np.newaxis, :, :]
                    probs = session.run(None, {input_name: tensor})[0][0]
                    idx = int(np.argmax(probs))
                    conf = float(probs[idx])
                    if idx < len(FERPLUS_LABELS):
                        label = FERPLUS_LABELS[idx]
                    break
            except Exception:
                pass
    except Exception:
        pass
    return face_present, label, conf


def local_transcript(audio_base64: str) -> str:
    """Best-effort Chinese ASR of a PCM16/16 kHz chunk; empty when unavailable."""
    if not audio_base64:
        return ""
    try:
        import numpy as np

        audio = np.frombuffer(base64.b64decode(audio_base64), dtype=np.int16)
        if audio.size == 0 or float(np.sqrt(np.mean(audio.astype(np.float32) ** 2))) <= 100:
            return ""
        if not (ASR_MODEL_DIR / "model.int8.onnx").exists() or not (ASR_MODEL_DIR / "tokens.txt").exists():
            return ""
        recognizer = _asr_recognizer()
        stream = recognizer.create_stream()
        stream.accept_waveform(16000, audio.tolist())
        recognizer.decode_stream(stream)
        return stream.result.text.strip()
    except Exception:
        return ""
