"""Populate reserved Mach-O profiling commands from embedded DWARF information."""
import argparse
from pathlib import Path
import re
import struct
import subprocess


def augment(source, destination, dwarf_path, frame_path):
    """Write local function symbols and function-start deltas, then sign the copy."""
    data = bytearray(source.read_bytes())
    if struct.unpack_from('<I', data)[0] != 0xFEEDFACF:
        raise ValueError('Expected a little-endian 64-bit Mach-O executable')
    commands = {}
    sections = []
    offset = 32
    text_address = None
    linkedit = None
    ordinal = 0
    for index in range(struct.unpack_from('<I', data, 16)[0]):
        command, size = struct.unpack_from('<II', data, offset)
        commands[command] = offset
        if command == 0x19:
            segment = bytes(data[offset + 8:offset + 24]).rstrip(b'\0')
            if segment == b'__TEXT':
                text_address = struct.unpack_from('<Q', data, offset + 24)[0]
            if segment == b'__LINKEDIT':
                linkedit = offset
            for number in range(struct.unpack_from('<I', data, offset + 64)[0]):
                section = offset + 72 + number * 80
                ordinal += 1
                address, length = struct.unpack_from('<QQ', data, section + 32)
                flags = struct.unpack_from('<I', data, section + 64)[0]
                if flags & (0x80000000 | 0x400):
                    sections.append((address, address + length, ordinal))
        offset += size
    if not all(command in commands for command in (0x2, 0x26, 0x1D)):
        raise ValueError('The executable must reserve LC_SYMTAB and LC_FUNCTION_STARTS commands')
    if text_address is None or linkedit is None:
        raise ValueError('Missing executable segments')
    signature = commands[0x1D]
    signature_offset, signature_size = struct.unpack_from('<II', data, signature + 8)
    if signature_offset + signature_size != len(data):
        raise ValueError('Expected the existing code signature at the end of the file')
    functions = {}
    for record in re.split(r'(?m)^0x[0-9a-f]+:', dwarf_path.read_text()):
        if 'DW_TAG_subprogram' not in record.split('\n', 1)[0]:
            continue
        low = re.search(r'DW_AT_low_pc\s+\((0x[0-9a-f]+)\)', record)
        name = re.search(r'DW_AT_linkage_name\s+\("(.*)"\)', record)
        if name is None:
            name = re.search(r'DW_AT_name\s+\("(.*)"\)', record)
        if low and name:
            address = int(low[1], 16)
            section = next((number for begin, end, number in sections if begin <= address < end), None)
            if section is not None:
                functions.setdefault(address, (name[1], section))
    if not functions:
        raise ValueError('No concrete DWARF functions found')
    starts = set(functions)
    for match in re.finditer(r'\bpc=([0-9a-f]+)\.\.\.', frame_path.read_text()):
        address = int(match[1], 16)
        if any(begin <= address < end for begin, end, number in sections):
            starts.add(address)
    function_data = bytearray()
    previous = text_address
    for address in sorted(starts):
        delta = address - previous
        if delta <= 0:
            raise ValueError('Function addresses must follow the Mach-O header')
        while delta >= 0x80:
            function_data.append((delta & 0x7F) | 0x80)
            delta >>= 7
        function_data.append(delta)
        previous = address
    function_data.append(0)
    strings = bytearray(b'\0')
    symbols = bytearray()
    for address, (name, section) in sorted(functions.items()):
        symbols.extend(struct.pack('<IBBHQ', len(strings), 0x0E, section, 0, address))
        strings.extend(name.encode() + b'\0')
    previous_signature = data[signature_offset:]
    del data[signature_offset:]
    function_offset = len(data)
    data.extend(function_data)
    data.extend(b'\0' * (-len(data) % 8))
    symbol_offset = len(data)
    data.extend(symbols)
    string_offset = len(data)
    data.extend(strings)
    data.extend(b'\0' * (-len(data) % 16))
    struct.pack_into('<IIII', data, commands[0x2] + 8,
                     symbol_offset, len(functions), string_offset, len(strings))
    struct.pack_into('<II', data, commands[0x26] + 8, function_offset, len(function_data))
    struct.pack_into('<II', data, signature + 8, len(data), len(previous_signature))
    data.extend(previous_signature)
    linkedit_offset = struct.unpack_from('<Q', data, linkedit + 40)[0]
    length = len(data) - linkedit_offset
    struct.pack_into('<Q', data, linkedit + 48, length)
    struct.pack_into('<Q', data, linkedit + 32, (length + 16383) // 16384 * 16384)
    destination.write_bytes(data)
    destination.chmod(0o755)
    subprocess.run(['codesign', '--force', '--sign', '-', str(destination)], check=True)
    print(f'Added {len(functions)} named functions and {len(starts)} function starts to {destination}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('dwarf', type=Path)
    parser.add_argument('frames', type=Path)
    args = parser.parse_args()
    augment(args.source, args.destination, args.dwarf, args.frames)
