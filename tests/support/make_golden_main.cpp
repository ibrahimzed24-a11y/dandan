// Regenerates the golden MIDI file. Run after an intentional change to the
// writer or the compiled event format:
//   ./build/genesis_make_golden tests/golden/writer-golden.mid
#include "genesis/midi/writer.hpp"
#include "golden_sequence.hpp"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "tests/golden/writer-golden.mid";
    const auto sequence = genesis_test::golden_sequence();
    std::string error;
    if (!genesis::midi::write_smf_file(sequence, path, &error)) {
        std::fprintf(stderr, "failed: %s\n", error.c_str());
        return 1;
    }
    std::printf("wrote %s\n", path.c_str());
    return 0;
}
