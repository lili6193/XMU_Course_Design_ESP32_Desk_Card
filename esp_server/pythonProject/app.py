from __future__ import annotations

import copy
import json
import os
from datetime import datetime
from pathlib import Path
from typing import Any
from uuid import uuid4

from flask import (
    Flask,
    jsonify,
    redirect,
    render_template,
    request,
    send_file,
    send_from_directory,
    url_for,
)
from werkzeug.utils import secure_filename

from bitmap_generator import generate_bitmap


# ============================================================
# 基础目录
# ============================================================

BASE_DIR = Path(__file__).resolve().parent

DATA_FILE = BASE_DIR / "data.json"
UPLOAD_DIR = BASE_DIR / "upload"
OUTPUT_DIR = BASE_DIR / "output"

BITMAP_PNG = OUTPUT_DIR / "content.png"
BITMAP_BIN = OUTPUT_DIR / "content.bin"

BITMAP_WIDTH = 400
BITMAP_HEIGHT = 270
BITMAP_BYTES = BITMAP_WIDTH * BITMAP_HEIGHT // 8

UPLOAD_DIR.mkdir(parents=True, exist_ok=True)
OUTPUT_DIR.mkdir(parents=True, exist_ok=True)


# ============================================================
# Flask
# ============================================================

app = Flask(__name__)

# 最大上传文件 5 MB
app.config["MAX_CONTENT_LENGTH"] = 5 * 1024 * 1024

# Flask 返回 JSON 时直接显示中文，而不是 \uXXXX
app.json.ensure_ascii = False


# ============================================================
# 默认数据
# ============================================================

DEFAULT_DATA: dict[str, Any] = {
    "user": {
        "name": "",
        "organization": "",
    },

    "bitmap": {
        "width": BITMAP_WIDTH,
        "height": BITMAP_HEIGHT,
        "elements": [],
    },

    "weather": {
        "weather": "sun",
        "temperature": "--",
    },

    # 最多 5 项
    # 每项格式：
    # {
    #     "text": "完成课程设计",
    #     "done": false
    # }
    "schedule": [],

    # 最多 20 节
    # 每项格式：
    # {
    #     "week": 1,
    #     "startTime": "08:00",
    #     "endTime": "09:40",
    #     "name": "数字电路",
    #     "building": "集美楼",
    #     "room": "A101"
    # }
    "course": [],

    "meta": {
        "updatedAt": "",
    },
}


# ============================================================
# 通用工具
# ============================================================

def clamp(value: int, minimum: int, maximum: int) -> int:
    return max(minimum, min(value, maximum))


def to_int(value: Any, default: int = 0) -> int:
    try:
        return int(value)
    except (TypeError, ValueError):
        return default


def to_bool(value: Any) -> bool:
    if isinstance(value, bool):
        return value

    if isinstance(value, str):
        return value.strip().lower() in {
            "1",
            "true",
            "yes",
            "on",
            "checked",
        }

    return bool(value)


def touch_updated(data: dict[str, Any]) -> None:
    data.setdefault("meta", {})
    data["meta"]["updatedAt"] = datetime.now().isoformat(
        timespec="seconds"
    )


def normalize_data(raw: Any) -> dict[str, Any]:
    """
    补齐旧 data.json 中缺少的字段，同时限制数组长度。
    """

    data = copy.deepcopy(DEFAULT_DATA)

    if not isinstance(raw, dict):
        return data

    user = raw.get("user")
    if isinstance(user, dict):
        data["user"]["name"] = str(user.get("name", ""))
        data["user"]["organization"] = str(
            user.get("organization", "")
        )

    bitmap = raw.get("bitmap")
    if isinstance(bitmap, dict):
        elements = bitmap.get("elements", [])

        if isinstance(elements, list):
            data["bitmap"]["elements"] = elements

    weather = raw.get("weather")
    if isinstance(weather, dict):
        weather_type = str(
            weather.get("weather", "sun")
        )

        if weather_type not in {"sun", "cloud", "rain"}:
            weather_type = "sun"

        data["weather"]["weather"] = weather_type
        data["weather"]["temperature"] = str(
            weather.get("temperature", "--")
        )

    schedule = raw.get("schedule")
    if isinstance(schedule, list):
        data["schedule"] = schedule[:5]

    course = raw.get("course")
    if isinstance(course, list):
        data["course"] = course[:20]

    meta = raw.get("meta")
    if isinstance(meta, dict):
        data["meta"]["updatedAt"] = str(
            meta.get("updatedAt", "")
        )

    return data


def load_data() -> dict[str, Any]:
    if not DATA_FILE.exists():
        data = copy.deepcopy(DEFAULT_DATA)
        save_data(data)
        return data

    try:
        with DATA_FILE.open(
            "r",
            encoding="utf-8"
        ) as file:
            raw = json.load(file)

    except (
        OSError,
        json.JSONDecodeError
    ):
        raw = {}

    return normalize_data(raw)


def save_data(data: dict[str, Any]) -> None:
    """
    先写临时文件再替换，降低程序中断导致 data.json 损坏的概率。
    """

    normalized = normalize_data(data)
    temporary_file = DATA_FILE.with_suffix(".json.tmp")

    with temporary_file.open(
        "w",
        encoding="utf-8"
    ) as file:
        json.dump(
            normalized,
            file,
            ensure_ascii=False,
            indent=4,
        )

    os.replace(
        temporary_file,
        DATA_FILE
    )


def get_request_data() -> dict[str, Any]:
    """
    同时支持 JSON 请求和普通 HTML 表单请求。
    """

    if request.is_json:
        payload = request.get_json(silent=True)

        if isinstance(payload, dict):
            return payload

        return {}

    return request.form.to_dict()


# ============================================================
# Bitmap 元素检查
# ============================================================

def normalize_bitmap_elements(
    raw_elements: Any
) -> list[dict[str, Any]]:

    if not isinstance(raw_elements, list):
        return []

    elements: list[dict[str, Any]] = []

    for raw in raw_elements[:50]:
        if not isinstance(raw, dict):
            continue

        element_type = str(
            raw.get("type", "")
        )

        x = clamp(
            to_int(raw.get("x"), 0),
            0,
            BITMAP_WIDTH - 1,
        )

        y = clamp(
            to_int(raw.get("y"), 0),
            0,
            BITMAP_HEIGHT - 1,
        )

        element_id = str(
            raw.get("id") or uuid4().hex
        )

        # ----------------------------------------------------
        # 文字
        # ----------------------------------------------------

        if element_type == "text":
            text = str(
                raw.get("text", "")
            )

            if not text:
                continue

            elements.append({
                "id": element_id,
                "type": "text",
                "text": text,
                "x": x,
                "y": y,
                "size": clamp(
                    to_int(raw.get("size"), 48),
                    8,
                    220,
                ),
            })

        # ----------------------------------------------------
        # 图片
        # ----------------------------------------------------

        elif element_type == "image":
            relative_path = str(
                raw.get("path", "")
            ).replace("\\", "/")

            # 只允许引用服务器 upload 文件夹中的图片
            if not relative_path.startswith("upload/"):
                continue

            absolute_path = (
                BASE_DIR / relative_path
            ).resolve()

            try:
                absolute_path.relative_to(
                    UPLOAD_DIR.resolve()
                )
            except ValueError:
                continue

            if not absolute_path.is_file():
                continue

            elements.append({
                "id": element_id,
                "type": "image",
                "path": relative_path,
                "x": x,
                "y": y,
                "width": clamp(
                    to_int(raw.get("width"), 100),
                    1,
                    BITMAP_WIDTH,
                ),
                "height": clamp(
                    to_int(raw.get("height"), 100),
                    1,
                    BITMAP_HEIGHT,
                ),
            })

        # ----------------------------------------------------
        # 二维码
        # ----------------------------------------------------

        elif element_type == "qrcode":
            text = str(
                raw.get("text", "")
            )

            if not text:
                continue

            elements.append({
                "id": element_id,
                "type": "qrcode",
                "text": text,
                "x": x,
                "y": y,
                "size": clamp(
                    to_int(raw.get("size"), 90),
                    24,
                    250,
                ),
            })

    return elements


# ============================================================
# 初始化运行文件
# ============================================================

def ensure_runtime_files() -> None:
    data = load_data()
    save_data(data)

    if (
        not BITMAP_PNG.exists()
        or not BITMAP_BIN.exists()
    ):
        generate_bitmap(
            data["bitmap"]["elements"]
        )


# ============================================================
# 网页页面
# ============================================================

@app.get("/")
def index():
    return render_template(
        "index.html",
        data=load_data(),
    )


@app.get("/desk")
def desk_page():
    return render_template(
        "desk.html",
        data=load_data(),
    )


@app.get("/schedule")
def schedule_page():
    return render_template(
        "schedule.html",
        data=load_data(),
    )


@app.get("/course")
def course_page():
    return render_template(
        "course.html",
        data=load_data(),
    )


# ============================================================
# 用户信息
# ============================================================

@app.post("/save_user")
def save_user():
    payload = get_request_data()
    data = load_data()

    data["user"]["name"] = str(
        payload.get("name", "")
    ).strip()

    data["user"]["organization"] = str(
        payload.get("organization", "")
    ).strip()

    touch_updated(data)
    save_data(data)

    if request.is_json:
        return jsonify({
            "status": "ok",
            "user": data["user"],
        })

    return redirect(
        url_for("index")
    )


# ============================================================
# 天气
# ============================================================

@app.post("/save_weather")
def save_weather():
    payload = get_request_data()
    data = load_data()

    weather_type = str(
        payload.get("weather", "sun")
    )

    if weather_type not in {
        "sun",
        "cloud",
        "rain",
    }:
        weather_type = "sun"

    data["weather"] = {
        "weather": weather_type,
        "temperature": str(
            payload.get("temperature", "--")
        ).strip() or "--",
    }

    touch_updated(data)
    save_data(data)

    if request.is_json:
        return jsonify({
            "status": "ok",
            "weather": data["weather"],
        })

    return redirect(
        url_for("index")
    )


# ============================================================
# 日程
# ============================================================

@app.post("/save_schedule")
def save_schedule():
    payload = request.get_json(silent=True)

    if isinstance(payload, dict):
        raw_schedule = payload.get(
            "schedule",
            []
        )
    elif isinstance(payload, list):
        raw_schedule = payload
    else:
        raw_schedule = []

    schedule: list[dict[str, Any]] = []

    if isinstance(raw_schedule, list):
        for item in raw_schedule[:5]:
            if not isinstance(item, dict):
                continue

            text = str(
                item.get("text", "")
            ).strip()

            if not text:
                continue

            schedule.append({
                "text": text,
                "done": to_bool(
                    item.get("done", False)
                ),
            })

    data = load_data()
    data["schedule"] = schedule

    touch_updated(data)
    save_data(data)

    return jsonify({
        "status": "ok",
        "schedule": schedule,
        "count": len(schedule),
    })


# ============================================================
# 课程
# ============================================================

@app.post("/save_course")
def save_course():
    payload = request.get_json(silent=True)

    if isinstance(payload, dict):
        raw_course = payload.get(
            "course",
            []
        )
    elif isinstance(payload, list):
        raw_course = payload
    else:
        raw_course = []

    courses: list[dict[str, Any]] = []

    if isinstance(raw_course, list):
        for item in raw_course[:20]:
            if not isinstance(item, dict):
                continue

            name = str(
                item.get("name", "")
            ).strip()

            if not name:
                continue

            week = clamp(
                to_int(item.get("week"), 1),
                1,
                7,
            )

            courses.append({
                "week": week,
                "startTime": str(
                    item.get(
                        "startTime",
                        item.get("start", "")
                    )
                ).strip(),

                "endTime": str(
                    item.get(
                        "endTime",
                        item.get("end", "")
                    )
                ).strip(),

                "name": name,

                "building": str(
                    item.get("building", "")
                ).strip(),

                "room": str(
                    item.get("room", "")
                ).strip(),
            })

    data = load_data()
    data["course"] = courses

    touch_updated(data)
    save_data(data)

    return jsonify({
        "status": "ok",
        "course": courses,
        "count": len(courses),
    })


# ============================================================
# 上传图片
# ============================================================

ALLOWED_IMAGE_EXTENSIONS = {
    ".png",
    ".jpg",
    ".jpeg",
    ".bmp",
    ".webp",
}


@app.post("/upload_image")
def upload_image():
    uploaded_file = request.files.get("file")

    if uploaded_file is None:
        return jsonify({
            "status": "error",
            "message": "没有收到图片文件",
        }), 400

    original_name = secure_filename(
        uploaded_file.filename or ""
    )

    extension = Path(
        original_name
    ).suffix.lower()

    if extension not in ALLOWED_IMAGE_EXTENSIONS:
        return jsonify({
            "status": "error",
            "message": "仅支持 PNG、JPG、JPEG、BMP、WEBP",
        }), 400

    stored_name = (
        f"{uuid4().hex}{extension}"
    )

    stored_path = (
        UPLOAD_DIR / stored_name
    )

    uploaded_file.save(
        stored_path
    )

    return jsonify({
        "status": "ok",
        "originalName": original_name,
        "filename": stored_name,

        # bitmap_generator.py 使用的本地相对路径
        "path": f"upload/{stored_name}",

        # 网页预览使用的地址
        "url": url_for(
            "uploaded_file",
            filename=stored_name,
        ),
    })


@app.get("/uploads/<path:filename>")
def uploaded_file(filename: str):
    return send_from_directory(
        str(UPLOAD_DIR),
        filename,
    )


# ============================================================
# 保存 Bitmap 自由布局
# ============================================================

@app.post("/save_bitmap")
def save_bitmap():
    payload = request.get_json(silent=True)

    if not isinstance(payload, dict):
        return jsonify({
            "status": "error",
            "message": "请求数据必须是 JSON 对象",
        }), 400

    elements = normalize_bitmap_elements(
        payload.get("elements", [])
    )

    data = load_data()

    data["bitmap"] = {
        "width": BITMAP_WIDTH,
        "height": BITMAP_HEIGHT,
        "elements": elements,
    }

    touch_updated(data)
    save_data(data)

    try:
        generate_bitmap(elements)

    except Exception as error:
        return jsonify({
            "status": "error",
            "message": f"Bitmap 生成失败：{error}",
        }), 500

    return jsonify({
        "status": "ok",
        "width": BITMAP_WIDTH,
        "height": BITMAP_HEIGHT,
        "bytes": BITMAP_BYTES,
        "elementCount": len(elements),
        "previewUrl": (
            f"/preview?t={int(datetime.now().timestamp())}"
        ),
    })


# ============================================================
# Bitmap 预览
# ============================================================

@app.get("/preview")
def preview():
    if not BITMAP_PNG.exists():
        generate_bitmap([])

    response = send_file(
        BITMAP_PNG,
        mimetype="image/png",
    )

    response.headers["Cache-Control"] = (
        "no-store, no-cache, must-revalidate, max-age=0"
    )

    response.headers["Pragma"] = "no-cache"
    response.headers["Expires"] = "0"

    return response


# ============================================================
# ESP32 API
# ============================================================

@app.get("/api/user")
def api_user():
    return jsonify(
        load_data()["user"]
    )


@app.get("/api/weather")
def api_weather():
    return jsonify(
        load_data()["weather"]
    )


@app.get("/api/schedule")
def api_schedule():
    return jsonify(
        load_data()["schedule"]
    )


@app.get("/api/course")
def api_course():
    return jsonify(
        load_data()["course"]
    )


@app.get("/api/bitmap")
def api_bitmap():
    if not BITMAP_BIN.exists():
        generate_bitmap([])

    response = send_file(
        BITMAP_BIN,
        mimetype="application/octet-stream",
        as_attachment=False,
    )

    response.headers["Cache-Control"] = "no-store"
    response.headers["X-Bitmap-Width"] = str(
        BITMAP_WIDTH
    )
    response.headers["X-Bitmap-Height"] = str(
        BITMAP_HEIGHT
    )
    response.headers["X-Bitmap-Bytes"] = str(
        BITMAP_BYTES
    )

    return response


@app.get("/api/bitmap/meta")
def api_bitmap_meta():
    data = load_data()

    return jsonify({
        "width": BITMAP_WIDTH,
        "height": BITMAP_HEIGHT,
        "bytes": BITMAP_BYTES,
        "ready": BITMAP_BIN.exists(),
        "elementCount": len(
            data["bitmap"]["elements"]
        ),
    })


@app.get("/api/all")
def api_all():
    """
    可选总接口。

    ESP32后续也可以只访问一次该接口，
    同时获得用户、天气、日程和课程数据。
    Bitmap仍单独下载。
    """

    data = load_data()

    return jsonify({
        "user": data["user"],
        "weather": data["weather"],
        "schedule": data["schedule"],
        "course": data["course"],
        "bitmap": {
            "width": BITMAP_WIDTH,
            "height": BITMAP_HEIGHT,
            "bytes": BITMAP_BYTES,
            "ready": BITMAP_BIN.exists(),
        },
        "meta": data["meta"],
    })


@app.get("/api/status")
def api_status():
    data = load_data()

    return jsonify({
        "status": "online",
        "server": "ESP32 Desk Card Server",
        "screen": {
            "width": 400,
            "height": 300,
            "statusBarHeight": 30,
            "bitmapWidth": BITMAP_WIDTH,
            "bitmapHeight": BITMAP_HEIGHT,
        },
        "scheduleCount": len(
            data["schedule"]
        ),
        "courseCount": len(
            data["course"]
        ),
        "updatedAt": data["meta"]["updatedAt"],
    })


@app.get("/api/test")
def api_test():
    return jsonify({
        "message": "hello esp32",
        "status": "ok",
    })


# ============================================================
# 错误处理
# ============================================================

@app.errorhandler(413)
def file_too_large(_error):
    return jsonify({
        "status": "error",
        "message": "上传文件不能超过 5 MB",
    }), 413


# ============================================================
# 启动
# ============================================================

ensure_runtime_files()


if __name__ == "__main__":
    app.run(
        host="0.0.0.0",
        port=5000,
        debug=False,
    )