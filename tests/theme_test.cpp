#include <gtest/gtest.h>

#include <cstring>
#include <fstream>
#include <iterator>

#include "theme/theme.h"

namespace {

struct Reader {
    std::vector<char> data;
    std::size_t pos = 0;
    template <typename T>
    T get() {
        T v{};
        std::memcpy(&v, data.data() + pos, sizeof(T));
        pos += sizeof(T);
        return v;
    }
};

}  // namespace

TEST(Mcu, MatchesTheOfficialImplementationForEveryRole) {
    std::ifstream in(std::string(PIXELBOY_TEST_DATA) + "/mcu-golden.bin", std::ios::binary);
    ASSERT_TRUE(in) << "missing golden data";
    Reader r{{std::istreambuf_iterator<char>(in), {}}};
    ASSERT_EQ(std::string(r.data.data(), 4), "MCUG");
    r.pos = 4;
    const auto roleCount = r.get<std::uint32_t>();
    std::vector<std::string> roles;
    for (std::uint32_t i = 0; i < roleCount; ++i) {
        const auto len = r.get<std::uint8_t>();
        roles.emplace_back(r.data.data() + r.pos, len);
        r.pos += len;
    }
    const auto schemes = r.get<std::uint32_t>();
    int mismatches = 0;
    int checked = 0;
    for (std::uint32_t s = 0; s < schemes; ++s) {
        const auto seed = r.get<std::uint32_t>();
        const auto variant = static_cast<pb::mcu::Variant>(r.get<std::uint8_t>());
        const bool dark = r.get<std::uint8_t>() != 0;
        const auto contrast = r.get<double>();
        const pb::mcu::DynamicScheme scheme(pb::mcu::Hct::fromArgb(seed), variant, dark, contrast);
        const auto generated = pb::mcu::generateRoles(scheme);
        for (const auto& role : roles) {
            const auto expected = r.get<std::uint32_t>();
            ++checked;
            if (generated.at(role) != expected && ++mismatches <= 5) {
                ADD_FAILURE() << std::hex << seed << " " << role << " expected " << expected << " got " << generated.at(role);
            }
        }
    }
    EXPECT_EQ(mismatches, 0);
    EXPECT_GT(checked, 50000);
}

TEST(Theme, ResolverFollowsOsAndPrefs) {
    pb::theme::Prefs prefs;
    pb::theme::OsSignals os;
    os.prefersDark = true;
    EXPECT_TRUE(pb::theme::resolve(prefs, os).dark);
    prefs.mode = pb::theme::Mode::Light;
    EXPECT_FALSE(pb::theme::resolve(prefs, os).dark);
    prefs.seedSource = pb::theme::SeedSource::WindowsAccent;
    os.accent = 0x0078D4;
    EXPECT_EQ(pb::theme::resolve(prefs, os).seed, 0xFF0078D4U);
    os.highContrast = true;
    const auto e = pb::theme::resolve(prefs, os);
    EXPECT_EQ(e.contrastLevel, 1.0);
    EXPECT_TRUE(e.boldFocus);
    os.reducedMotion = true;
    EXPECT_FALSE(pb::theme::resolve(prefs, os).motion);
}

TEST(Theme, TextPairsMeetWcagAaAcrossSeedsStylesAndModes) {
    const std::vector<std::pair<std::string, std::string>> pairs = {{"primary", "on-primary"},
                                                                    {"primary-container", "on-primary-container"},
                                                                    {"secondary-container", "on-secondary-container"},
                                                                    {"surface", "on-surface"},
                                                                    {"surface-container-high", "on-surface"},
                                                                    {"error", "on-error"},
                                                                    {"inverse-surface", "inverse-on-surface"}};
    for (pb::mcu::Argb seed : {0xFF2563EBU, 0xFFFFFF00U, 0xFF0000FFU, 0xFF808080U, 0xFF65A30DU, 0xFFDB2777U}) {
        for (int style = 0; style < 6; ++style) {
            for (bool dark : {false, true}) {
                pb::theme::Prefs prefs;
                prefs.seed = seed;
                prefs.style = static_cast<pb::theme::Style>(style);
                prefs.mode = dark ? pb::theme::Mode::Dark : pb::theme::Mode::Light;
                prefs.contrast = pb::theme::Contrast::Standard;
                const auto t = pb::theme::generate(pb::theme::resolve(prefs, {}));
                for (const auto& [bg, fg] : pairs) EXPECT_GE(pb::mcu::contrastRatio(t[bg], t[fg]), 4.5) << bg << " " << seed;
                EXPECT_GE(pb::mcu::contrastRatio(t.success.color, t.success.onColor), 4.5);
                EXPECT_GE(pb::mcu::contrastRatio(t.screen[0], t.screen[3]), 4.5);
            }
        }
    }
}

TEST(Theme, ParsesHexColours) {
    EXPECT_EQ(pb::theme::parseHex("#2563EB"), 0xFF2563EBU);
    EXPECT_EQ(pb::theme::parseHex("abc"), 0xFFAABBCCU);
    EXPECT_FALSE(pb::theme::parseHex("#12345").has_value());
    EXPECT_FALSE(pb::theme::parseHex("zzzzzz").has_value());
    EXPECT_EQ(pb::theme::toHex(0xFF0A0B0C), "#0A0B0C");
}
