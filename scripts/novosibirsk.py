import argparse
import io
import json
import re
import sys
import zipfile
from pathlib import Path
from xml.etree import ElementTree

MAX_FILE = 8 * 1024 * 1024
MAX_XML = 24 * 1024 * 1024
TYPES = ("Троллейбус", "Трамвай", "Автобус", "Маршрутное такси")


def read_xml(archive, name):
    if archive.getinfo(name).file_size > MAX_XML:
        raise ValueError("Слишком большой лист XLSX.")
    return ElementTree.fromstring(archive.read(name))


def parse_xlsx(data):
    if len(data) > MAX_FILE:
        raise ValueError("Слишком большой файл XLSX.")
    routes = []
    transport = ""
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        strings = []
        if "xl/sharedStrings.xml" in archive.namelist():
            strings = [cell_text(item) for item in read_xml(archive, "xl/sharedStrings.xml")]
        sheet = read_xml(archive, "xl/worksheets/sheet1.xml")
        headers = False
        for row in sheet.findall(".//{*}row"):
            cells = {}
            for cell in row.findall("{*}c"):
                column = re.sub(r"[0-9]+$", "", cell.get("r", ""))
                value = cell.findtext("{*}v") or ""
                if cell.get("t") == "s":
                    value = strings[int(value)]
                if cell.get("t") == "inlineStr":
                    inline = cell.find("{*}is")
                    value = cell_text(inline) if inline is not None else ""
                cells[column] = " ".join(value.split())
            first = cells.get("A", "")
            fields = [cells.get(column, "") for column in ("B", "C", "D", "P")]
            if all(word in field.lower() for word, field in zip(
                    ("регистрационный", "порядковый", "наименование", "максимальное количество"), fields)):
                headers = True
                continue
            section = re.fullmatch(r"[1-4]\.\s+(.+)", first)
            if section and section[1] in TYPES:
                transport = section[1]
                continue
            if re.match(r"^\d{2}[А-Яа-я]", fields[0]) or (transport and first.isdecimal()):
                if not headers or not transport or not all(fields[:3]):
                    raise ValueError("Неполная строка маршрута в XLSX.")
                status = "В реестре" if first.isdecimal() else first or "На проверку"
                routes.append(dict(zip(("registration", "number", "title", "limit"), fields),
                                   type=transport, status=status))
    if not headers or not routes:
        raise ValueError("Формат муниципального реестра изменился или в нём нет маршрутов.")
    return routes


def cell_text(element):
    return "".join(node.text or "" for node in element.findall(".//{*}t"))


def encode_registry(routes):
    return json.dumps({"version": 1, "city": "Новосибирск", "routes": routes},
                      ensure_ascii=False).encode("utf-8")


def main():
    parser = argparse.ArgumentParser(description="Чтение локального XLSX реестра Новосибирска")
    parser.add_argument("--xlsx", type=Path, required=True)
    options = parser.parse_args()
    with options.xlsx.open("rb") as source:
        sys.stdout.buffer.write(encode_registry(parse_xlsx(source.read(MAX_FILE + 1))))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, zipfile.BadZipFile, KeyError, IndexError, ElementTree.ParseError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
