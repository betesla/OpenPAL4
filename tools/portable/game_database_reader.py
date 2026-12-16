"""只读解析原数据库；流程对应GameDataFileLoader与GameDbArchiveReader。"""
import math
import struct


class Reader:
    def __init__(self, data):
        self.data, self.offset = data, 0

    def take(self, size):
        if size < 0 or size > len(self.data) - self.offset:
            raise ValueError(f'数据库在{self.offset}处截断')
        result = self.data[self.offset:self.offset + size]
        self.offset += size
        return result

    def word(self):
        return struct.unpack('<I', self.take(4))[0]

    def count(self, limit=100000):
        value = self.word()
        if value > limit:
            raise ValueError('数据库计数超出限制')
        return value

    def text(self):
        return self.take(self.count(1024 * 1024)).split(b'\0', 1)[0].decode('gbk')

    def marker(self, expected):
        if self.word() != expected:
            raise ValueError(f'数据库在{self.offset - 4}处标记不符')


def read_database(data):
    reader = Reader(data)
    if reader.text() != 'GAME_DB_FLAG':
        raise ValueError('数据库签名不符')
    reader.marker(20060228)
    properties, tables = {}, {}
    for _ in range(reader.count(4096)):
        name = reader.text()
        if name in properties:
            raise ValueError('数据库属性重名')
        reader.marker(20060303)
        label = reader.text()
        entries = [(struct.unpack('<i', reader.take(4))[0], reader.text()) for _ in range(reader.count())]
        reader.marker(20060304)
        properties[name] = {'label': label, 'entries': entries}
    for _ in range(reader.count(4096)):
        name = reader.text()
        if name in tables:
            raise ValueError('数据库表重名')
        reader.marker(20060225)
        if reader.text() != name:
            raise ValueError('数据库内外表名不符')
        description = reader.text()
        attribute, fields, rows = reader.word(), reader.count(4096), reader.count()
        schema = []
        for _ in range(fields):
            field, kind = reader.text(), reader.word()
            if kind not in (1, 2, 3):
                raise ValueError('未知数据库字段类型')
            schema.append({'name': field, 'type': kind, 'label': reader.text(), 'detail': reader.text()})
        records = []
        for _ in range(rows):
            reader.marker(20060223)
            record = []
            for field in schema:
                if field['type'] == 2:
                    value = reader.text()
                elif field['type'] == 1:
                    value = reader.word()
                else:
                    value = struct.unpack('<f', reader.take(4))[0]
                    if not math.isfinite(value):
                        raise ValueError('数据库包含非有限浮点数')
                record.append(value)
            reader.marker(20060224)
            records.append(record)
        reader.marker(20060226)
        tables[name] = {'description': description, 'attribute': attribute, 'fields': schema, 'rows': records}
    if reader.offset != len(data):
        raise ValueError('数据库包含尾随数据')
    return {'properties': properties, 'tables': tables, 'bytes_consumed': reader.offset}
