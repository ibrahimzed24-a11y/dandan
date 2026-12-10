#!/usr/bin/env python3
"""Independent check of an exported GENESIS MIDI file.

This does not use the C++ engine at all. It parses the .mid bytes with a
separate implementation (the way a DAW would) and cross-checks them against the
project JSON: note count, every note position and duration, the tempo, the PPQ,
and that every pitch belongs to the project's key.

Usage: tools/verify_midi.py <file.mid> [project.json]
Exit code 0 means every check passed.
"""
import json
import sys


def read_vlq(data, pos):
    value = 0
    for _ in range(4):
        if pos >= len(data):
            raise ValueError("truncated variable-length quantity")
        byte = data[pos]
        pos += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, pos
    raise ValueError("variable-length quantity too long")


def parse_smf(data):
    if data[0:4] != b"MThd":
        raise ValueError("not a MIDI file: missing MThd")
    header_len = int.from_bytes(data[4:8], "big")
    fmt = int.from_bytes(data[8:10], "big")
    ntracks = int.from_bytes(data[10:12], "big")
    division = int.from_bytes(data[12:14], "big")
    pos = 8 + header_len
    tracks = []
    tempo = None
    timesig = None
    names = []
    for index in range(ntracks):
        if data[pos:pos + 4] != b"MTrk":
            raise ValueError("expected MTrk at %d" % pos)
        length = int.from_bytes(data[pos + 4:pos + 8], "big")
        pos += 8
        end = pos + length
        tick = 0
        status = 0
        open_notes = []
        notes = []
        name = None
        while pos < end:
            delta, pos = read_vlq(data, pos)
            tick += delta
            byte = data[pos]
            if byte < 0x80:
                if status == 0:
                    raise ValueError("data byte with no running status")
                current = status
            else:
                pos += 1
                current = byte
                if current < 0xF0:
                    status = current
            if current == 0xFF:
                meta_type = data[pos]
                pos += 1
                meta_len, pos = read_vlq(data, pos)
                payload = data[pos:pos + meta_len]
                pos += meta_len
                if meta_type == 0x51:
                    tempo = int.from_bytes(payload, "big")
                elif meta_type == 0x58:
                    timesig = (payload[0], 1 << payload[1])
                elif meta_type == 0x03:
                    name = payload.decode("latin-1")
                continue
            if current in (0xF0, 0xF7):
                sysex_len, pos = read_vlq(data, pos)
                pos += sysex_len
                continue
            command = current & 0xF0
            channel = (current & 0x0F) + 1
            size = 1 if command in (0xC0, 0xD0) else 2
            d1 = data[pos]
            d2 = data[pos + 1] if size == 2 else 0
            pos += size
            if command == 0x90 and d2 > 0:
                open_notes.append((channel, d1, d2, tick))
            elif command == 0x80 or (command == 0x90 and d2 == 0):
                for i in range(len(open_notes) - 1, -1, -1):
                    if open_notes[i][0] == channel and open_notes[i][1] == d1:
                        _, note, velocity, start = open_notes.pop(i)
                        notes.append({"track": index, "channel": channel, "note": note,
                                      "velocity": velocity, "start": start,
                                      "duration": tick - start})
                        break
                else:
                    raise ValueError("note-off with no matching note-on")
        if open_notes:
            raise ValueError("%d note-on(s) never closed in track %d" % (len(open_notes), index))
        tracks.append(notes)
        names.append(name)
        pos = end
    return {"format": fmt, "ntracks": ntracks, "division": division,
            "tempo": tempo, "timesig": timesig, "tracks": tracks, "names": names}


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    midi_path = sys.argv[1]
    project_path = sys.argv[2] if len(sys.argv) > 2 else None
    with open(midi_path, "rb") as handle:
        data = handle.read()
    smf = parse_smf(data)
    all_notes = [note for track in smf["tracks"] for note in track]

    print("file        : %s (%d bytes)" % (midi_path, len(data)))
    print("format      : %d, %d tracks, %d ppq" % (smf["format"], smf["ntracks"], smf["division"]))
    if smf["tempo"]:
        print("tempo       : %.3f bpm (%d us per quarter)" % (60000000.0 / smf["tempo"], smf["tempo"]))
    if smf["timesig"]:
        print("meter       : %d/%d" % smf["timesig"])
    print("notes       : %d total, per track %s" % (len(all_notes), [len(t) for t in smf["tracks"]]))
    if all_notes:
        pitches = [note["note"] for note in all_notes]
        print("pitch range : %d..%d" % (min(pitches), max(pitches)))
        ordered = sorted(all_notes, key=lambda n: (n["start"], n["note"]))
        print("first notes : " + ", ".join(
            "%d@%d+%d" % (n["note"], n["start"], n["duration"]) for n in ordered[:8]))

    failures = []
    if project_path is None:
        print("\nno project file given: structural checks only")
    else:
        with open(project_path, "r", encoding="utf-8") as handle:
            project = json.load(handle)
        expected = []
        for pattern in project["patterns"]:
            for note in pattern["notes"]:
                expected.append((note["start"], note["duration"], note["pitch"]))
        actual = [(note["start"], note["duration"], note["note"]) for note in all_notes]
        print("\nproject     : %s, seed %s, %s" % (project["name"], project["seed"], project["key"]["scale"]))
        if sorted(expected) == sorted(actual):
            print("CHECK ok    : every project note appears once with the same start, duration and pitch")
        else:
            failures.append("note sets differ: %d in project, %d in file" % (len(expected), len(actual)))

        if smf["division"] == project["tempo"]["ppq"]:
            print("CHECK ok    : PPQ matches the project (%d)" % smf["division"])
        else:
            failures.append("ppq mismatch")

        expected_tempo = round(60000000.0 / project["tempo"]["bpm"])
        if abs(smf["tempo"] - expected_tempo) <= 1:
            print("CHECK ok    : tempo matches %.3f bpm" % project["tempo"]["bpm"])
        else:
            failures.append("tempo mismatch: %d vs %d" % (smf["tempo"], expected_tempo))

        tonic = project["key"]["tonic_pc"]
        degrees = set(project["key"]["degrees"])
        outside = [note for note in all_notes if (note["note"] - tonic) % 12 not in degrees]
        if not outside:
            print("CHECK ok    : every note is in the project's key (tonic pc %d, degrees %s)"
                  % (tonic, sorted(degrees)))
        else:
            failures.append("%d note(s) outside the key, e.g. %s" % (len(outside), outside[:3]))

        spans = sorted({note["start"] for note in all_notes})
        if len(spans) > 1:
            print("CHECK ok    : %d distinct onsets, last at tick %d" % (len(spans), spans[-1]))

    if failures:
        print("\nFAILED")
        for failure in failures:
            print("  - %s" % failure)
        return 1
    print("\nall checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
