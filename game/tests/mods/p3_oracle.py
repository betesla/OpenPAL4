"""Compare the P3 native fallback against the exact pre-refactor source, not itself.

Use the same host compiler and input generator on both sides. The old formula
is read from Git, never copied into the game or linked to a release target.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
COMBAT = ROOT / "game/core/combat"
FORMULA = COMBAT / "combat_normal_damage_calculator.cpp"

DRIVER = r"""
#include "tests/mods/physical_vectors.cpp"
#include <iostream>
int main(){
    using namespace pal4;
    using namespace pal4::mods;
    using F = CombatNormalDamageCalculator;
    for (U i=0;i<4096;++i) {
        Fixture rt(i);
        CombatDamagePair pair{};
        const float power=(static_cast<int>(i%256)-16)/49.0f;
        auto record=[&](CombatDamagePair* out){
            if(out!=&pair)throw std::logic_error("wrong alias");
            std::cout<<std::bit_cast<U>(out->main)<<' '<<std::bit_cast<U>(out->secondary)
                     <<' '<<rt.draws<<' '<<std::mt19937(rt.rng)();
            for(auto [op,a,b]:rt.reads)std::cout<<' '<<op<<':'<<a<<':'<<b;
            std::cout<<'\n';
            rt.reads.clear();
        };
        record(F::CalculateExtended(pair,attacker,defender,i%3==0,rt));
        record(F::CalculateSkill(pair,attacker,defender,i%5,power,rt));
        record(F::CalculateMagic(pair,attacker,defender,power,rt));
    }
}
"""


def run(cxx, folder, formula):
    exe = folder / "probe.exe"
    subprocess.run([cxx, "-std=c++20", "-O2", "-I", ROOT / "game", folder / "driver.cpp",
                    formula, COMBAT / "combat_event_property.cpp", COMBAT / "physical_reference.cpp",
                    COMBAT / "physical_input.cpp", "-o", exe], check=True, cwd=folder)
    return subprocess.check_output([exe], cwd=folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--baseline", default="99f3fe4d5")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / "driver.cpp").write_text(DRIVER, encoding="utf8")
        previous = folder / FORMULA.name
        previous.write_bytes(subprocess.check_output(
            ["git", "show", args.baseline + ":" + FORMULA.relative_to(ROOT).as_posix()], cwd=ROOT))
        old = run(args.cxx, folder, previous)
        current = run(args.cxx, folder, FORMULA)
        for i, (a, b) in enumerate(zip(old.splitlines(), current.splitlines(), strict=True)):
            if a != b:
                raise ValueError(("seed", i//3, ("extended", "skill", "magic")[i%3], a, b))
        if len(current.splitlines()) != 12288:
            raise ValueError("Incomplete transcript")
        print("PASS", args.baseline, "12288 pairs, reads, RNG, aliases", hashlib.sha256(current).hexdigest())


if __name__ == "__main__":
    main()
