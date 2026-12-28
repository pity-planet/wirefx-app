// Data of the drivers. The keys are those of "drivers" in research/specs/cab.json,
// which names the source of every value. The remark says how sure the numbers are:
// T/S are resistance, resonance, Q and compliance; the cone is the break-up curve.
// Written by scripts/cab-data.js.
#include "Data.h"

#include <cstdio>
#include <cstdlib>
#include <iterator>

namespace mr::cab
{
namespace
{
// rola69: T/S our estimate; cone our estimate
constexpr Mode m_rola69[] {
    { 380.0f, 1.0f, -1.5f }, { 950.0f, 1.2f, 3.6f }, { 2300.0f, 2.0f, 5.0f }, { 3500.0f, 3.0f, -2.0f } };
// p8r: T/S calculated and maker; cone maker's graph
constexpr Mode m_p8r[] {
    { 280.0f, 2.83f, 1.0f }, { 938.0f, 1.12f, -3.0f }, { 1100.0f, 7.24f, 4.1f }, { 2125.0f, 9.0f, -2.2f },
    { 2938.0f, 0.79f, 11.9f }, { 3888.0f, 5.83f, 1.8f }, { 6879.0f, 2.36f, 4.5f }, { 9297.0f, 4.54f, -11.8f } };
// copperhead: T/S maker; cone maker's graph
constexpr Mode m_copperhead[] {
    { 446.0f, 2.44f, -1.0f }, { 872.0f, 3.28f, -1.0f }, { 1084.0f, 2.28f, 2.8f }, { 2182.0f, 6.81f, -2.1f },
    { 2530.0f, 1.25f, 6.8f }, { 3074.0f, 6.08f, -1.4f }, { 4041.0f, 3.88f, 3.3f }, { 6095.0f, 2.1f, -7.1f } };
// gen12: T/S our estimate; cone our estimate
constexpr Mode m_gen12[] {
    { 1100.0f, 3.5f, 1.6f }, { 1520.0f, 3.5f, -4.6f }, { 2250.0f, 1.8f, 7.4f }, { 3500.0f, 2.4f, 4.4f } };
// p12r: T/S calculated and maker; cone maker's graph
constexpr Mode m_p12r[] {
    { 332.0f, 0.7f, -1.2f }, { 934.0f, 4.98f, -6.2f }, { 1621.0f, 9.0f, -2.3f }, { 1881.0f, 1.26f, 12.0f },
    { 3670.0f, 0.76f, 7.7f }, { 5359.0f, 3.71f, -6.7f }, { 6906.0f, 6.61f, -4.0f }, { 10414.0f, 9.0f, -9.5f } };
// p12q: T/S calculated and maker; cone maker's graph
constexpr Mode m_p12q[] {
    { 775.0f, 0.95f, -1.1f }, { 1262.0f, 4.6f, 2.4f }, { 1550.0f, 5.54f, -8.3f }, { 1959.0f, 2.61f, 9.0f },
    { 3428.0f, 0.8f, 10.5f }, { 4795.0f, 4.21f, 6.5f }, { 5449.0f, 9.0f, -4.0f }, { 10090.0f, 9.0f, -3.0f } };
// oxford12: T/S our estimate and shop, review or forum; cone our estimate
constexpr Mode m_oxford12[] {
    { 500.0f, 1.2f, -1.8f }, { 1200.0f, 4.0f, 2.2f }, { 1560.0f, 6.0f, -4.5f }, { 2050.0f, 2.0f, 7.6f },
    { 3400.0f, 1.6f, 5.0f } };
// c12k: T/S calculated and maker; cone maker's graph
constexpr Mode m_c12k[] {
    { 748.0f, 3.6f, -1.0f }, { 1193.0f, 5.17f, 3.9f }, { 1511.0f, 5.22f, -5.4f }, { 1995.0f, 2.27f, 8.6f },
    { 3495.0f, 4.47f, 3.8f }, { 5020.0f, 9.0f, -4.4f }, { 6713.0f, 8.42f, -10.8f }, { 8660.0f, 9.0f, -3.2f } };
// field12: T/S our estimate; cone our estimate
constexpr Mode m_field12[] {
    { 900.0f, 2.5f, -2.0f }, { 1750.0f, 1.5f, 6.0f }, { 2900.0f, 2.6f, 2.2f } };
// evm12l: T/S shop, review or forum and maker; cone maker's graph
constexpr Mode m_evm12l[] {
    { 288.0f, 1.06f, -2.9f }, { 711.0f, 0.7f, 2.4f }, { 1483.0f, 2.74f, -3.0f }, { 3217.0f, 1.74f, 7.5f },
    { 4043.0f, 4.44f, -5.2f }, { 10500.0f, 4.07f, 16.2f } };
// g12m65: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_g12m65[] {
    { 1433.0f, 3.55f, -7.6f }, { 1777.0f, 3.54f, 3.2f }, { 2398.0f, 4.01f, 6.8f }, { 2734.0f, 9.0f, -1.5f },
    { 3702.0f, 2.17f, 5.4f }, { 7418.0f, 9.0f, -6.0f }, { 7883.0f, 6.14f, -5.9f }, { 8344.0f, 4.25f, -5.5f } };
// c90: T/S closest documented part and calculated; cone closest documented part
constexpr Mode m_c90[] {
    { 871.0f, 3.24f, -1.5f }, { 1316.0f, 3.95f, -5.5f }, { 1901.0f, 5.04f, -4.6f }, { 2578.0f, 1.25f, 10.8f },
    { 2651.0f, 6.25f, -3.4f }, { 4310.0f, 9.0f, -1.9f }, { 5083.0f, 4.42f, 8.8f }, { 6320.0f, 6.17f, -5.8f },
    { 260.0f, 0.9f, 1.4f } };
// blue: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_blue[] {
    { 454.0f, 0.7f, -0.4f }, { 920.0f, 8.49f, 1.5f }, { 1501.0f, 2.78f, -8.3f }, { 1788.0f, 5.75f, 2.5f },
    { 2430.0f, 4.61f, 3.7f }, { 2912.0f, 4.07f, -5.1f }, { 2923.0f, 0.84f, 8.6f }, { 7200.0f, 4.75f, -11.1f } };
// g12h30: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_g12h30[] {
    { 869.0f, 2.83f, -2.1f }, { 1568.0f, 3.31f, -8.0f }, { 2453.0f, 4.15f, 3.5f }, { 2781.0f, 7.0f, -2.4f },
    { 2924.0f, 0.7f, 7.7f }, { 3433.0f, 7.7f, 2.1f }, { 7086.0f, 4.04f, -7.1f }, { 8266.0f, 3.25f, -8.0f } };
// cl80: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_cl80[] {
    { 871.0f, 3.24f, -1.5f }, { 1316.0f, 3.95f, -5.5f }, { 1901.0f, 5.04f, -4.6f }, { 2578.0f, 1.25f, 10.8f },
    { 2651.0f, 6.25f, -3.4f }, { 4310.0f, 9.0f, -1.9f }, { 5083.0f, 4.42f, 8.8f }, { 6320.0f, 6.17f, -5.8f } };
// g12m25: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_g12m25[] {
    { 839.0f, 4.23f, 1.4f }, { 1039.0f, 0.7f, -2.1f }, { 1552.0f, 3.18f, -6.4f }, { 2742.0f, 0.79f, 10.3f },
    { 2771.0f, 6.34f, -7.9f }, { 3371.0f, 0.71f, 1.6f }, { 7200.0f, 3.48f, -10.4f }, { 10500.0f, 5.05f, 4.9f } };
// c12n: T/S maker; cone maker's graph
constexpr Mode m_c12n[] {
    { 821.0f, 2.02f, -1.8f }, { 1217.0f, 5.01f, 5.8f }, { 1565.0f, 9.0f, -7.8f }, { 2042.0f, 1.79f, 11.4f },
    { 3677.0f, 2.52f, 6.1f }, { 5219.0f, 9.0f, -4.6f }, { 7196.0f, 6.77f, -6.1f }, { 8258.0f, 1.39f, 1.9f } };
// v30: T/S shop, review or forum and maker; cone maker's graph
constexpr Mode m_v30[] {
    { 1027.0f, 9.0f, 1.1f }, { 1314.0f, 4.24f, -2.2f }, { 1474.0f, 8.72f, 1.7f }, { 2258.0f, 3.72f, 5.0f },
    { 2732.0f, 9.0f, -2.0f }, { 3415.0f, 1.81f, 10.2f }, { 4612.0f, 3.22f, 9.0f }, { 9939.0f, 4.6f, 7.9f } };
// roland12: T/S our estimate; cone our estimate
constexpr Mode m_roland12[] {
    { 450.0f, 1.2f, -1.0f }, { 1250.0f, 4.0f, 1.6f }, { 2350.0f, 2.0f, 6.5f }, { 3850.0f, 1.8f, 7.4f },
    { 5700.0f, 3.0f, 3.6f } };
// c12q: T/S calculated and maker; cone maker's graph
constexpr Mode m_c12q[] {
    { 280.0f, 0.7f, -0.7f }, { 1031.0f, 9.0f, -2.7f }, { 1401.0f, 8.81f, -1.6f }, { 1548.0f, 5.9f, -7.8f },
    { 2010.0f, 1.75f, 12.0f }, { 3683.0f, 1.16f, 11.5f }, { 5055.0f, 5.45f, -4.0f }, { 6900.0f, 2.88f, -7.8f } };
// p10r: T/S calculated and maker; cone maker's graph
constexpr Mode m_p10r[] {
    { 920.0f, 1.84f, -2.6f }, { 1125.0f, 3.74f, 3.9f }, { 1777.0f, 5.86f, -6.9f }, { 2101.0f, 1.64f, 9.1f },
    { 2418.0f, 9.0f, -2.6f }, { 3849.0f, 1.08f, 11.9f }, { 6935.0f, 9.0f, -2.5f }, { 10396.0f, 9.0f, 5.7f } };
// hm20: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_hm20[] {
    { 1437.0f, 2.57f, -7.1f }, { 1792.0f, 5.42f, 2.4f }, { 2512.0f, 1.85f, 7.8f }, { 2713.0f, 9.0f, -4.8f },
    { 3534.0f, 1.16f, 6.3f }, { 7068.0f, 8.43f, -8.5f }, { 7409.0f, 4.18f, -7.1f }, { 10500.0f, 9.0f, -4.1f } };
// g12t75: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_g12t75[] {
    { 1032.0f, 4.73f, 1.1f }, { 1324.0f, 3.79f, -3.9f }, { 1544.0f, 9.0f, 2.6f }, { 2305.0f, 3.67f, 9.1f },
    { 3149.0f, 4.53f, 6.4f }, { 4846.0f, 5.52f, 6.2f }, { 6482.0f, 5.1f, -9.5f }, { 9758.0f, 3.97f, -7.4f } };
// mv70: T/S closest documented part and shop, review or forum; cone closest documented part
constexpr Mode m_mv70[] {
    { 1027.0f, 9.0f, 1.1f }, { 1314.0f, 4.24f, -2.2f }, { 1474.0f, 8.72f, 1.7f }, { 2258.0f, 3.72f, 5.0f },
    { 2732.0f, 9.0f, -2.0f }, { 3415.0f, 1.81f, 10.2f }, { 4612.0f, 3.22f, 9.0f }, { 9939.0f, 4.6f, 7.9f },
    { 2900.0f, 1.1f, -1.4f } };
// mg30: T/S our estimate; cone our estimate
constexpr Mode m_mg30[] {
    { 700.0f, 1.5f, -0.8f }, { 1350.0f, 3.5f, -3.0f }, { 2350.0f, 1.7f, 6.2f }, { 3700.0f, 3.0f, 2.4f } };
// h55: T/S closest documented part and calculated and maker; cone maker's graph
constexpr Mode m_h55[] {
    { 714.0f, 1.68f, -0.9f }, { 1475.0f, 3.89f, -8.8f }, { 2851.0f, 6.41f, -10.3f }, { 3236.0f, 0.79f, 12.0f },
    { 3918.0f, 9.0f, -2.1f }, { 4802.0f, 9.0f, -2.0f }, { 7094.0f, 3.96f, -5.5f }, { 8728.0f, 7.19f, -2.1f } };
// fane: T/S our estimate and closest documented part and shop, review or forum and calculated; cone closest documented part
constexpr Mode m_fane[] {
    { 475.0f, 6.15f, 5.9f }, { 533.0f, 1.18f, -4.8f }, { 638.0f, 4.95f, 6.1f }, { 1524.0f, 4.35f, -9.8f },
    { 3130.0f, 5.17f, -6.7f }, { 3248.0f, 1.1f, 10.7f }, { 8018.0f, 7.19f, -11.7f }, { 9261.0f, 2.27f, -7.3f } };
// gb128: T/S maker; cone maker's graph
constexpr Mode m_gb128[] {
    { 720.0f, 2.05f, -1.0f }, { 1084.0f, 2.2f, 2.4f }, { 1490.0f, 3.46f, -8.0f }, { 2336.0f, 1.62f, 9.9f },
    { 3162.0f, 5.44f, 3.3f }, { 6844.0f, 4.97f, -10.2f }, { 9955.0f, 7.47f, -7.0f } };
// v128: T/S maker; cone maker's graph
constexpr Mode m_v128[] {
    { 1015.0f, 3.59f, 1.2f }, { 1377.0f, 4.24f, -4.5f }, { 2233.0f, 1.77f, 8.8f }, { 3261.0f, 4.67f, 4.6f },
    { 4779.0f, 3.55f, 1.8f }, { 7557.0f, 4.78f, -4.6f }, { 9562.0f, 7.37f, 2.3f } };
// governor: T/S maker; cone maker's graph
constexpr Mode m_governor[] {
    { 294.0f, 2.81f, -1.0f }, { 914.0f, 9.0f, -1.2f }, { 1382.0f, 4.35f, -5.2f }, { 2113.0f, 4.47f, 2.6f },
    { 2617.0f, 8.67f, -2.0f }, { 2625.0f, 0.87f, 7.2f }, { 7021.0f, 4.05f, -5.9f }, { 8034.0f, 2.84f, -6.6f } };
// gen8: T/S our estimate; cone our estimate
constexpr Mode m_gen8[] {
    { 1100.0f, 3.0f, 1.6f }, { 2900.0f, 1.3f, 6.5f }, { 4600.0f, 2.5f, 3.0f } };
// gen10: T/S our estimate; cone our estimate
constexpr Mode m_gen10[] {
    { 1100.0f, 3.0f, 2.0f }, { 2300.0f, 1.6f, 6.0f }, { 3900.0f, 2.0f, 4.6f } };
// gen15b: T/S our estimate; cone our estimate
constexpr Mode m_gen15b[] {
    { 700.0f, 2.0f, -0.8f }, { 1600.0f, 1.8f, 4.8f }, { 2500.0f, 3.0f, 2.2f } };
// gen18b: T/S our estimate; cone our estimate
constexpr Mode m_gen18b[] {
    { 500.0f, 1.6f, 0.8f }, { 1050.0f, 2.0f, 4.2f }, { 1600.0f, 3.0f, 2.0f } };
// gen10b: T/S our estimate; cone our estimate
constexpr Mode m_gen10b[] {
    { 1100.0f, 2.5f, 1.2f }, { 2300.0f, 2.0f, 4.8f }, { 3300.0f, 3.0f, 2.0f } };
// mark10: T/S our estimate; cone our estimate
constexpr Mode m_mark10[] {
    { 350.0f, 1.0f, 1.0f }, { 850.0f, 1.6f, 2.0f }, { 1900.0f, 2.0f, 4.8f }, { 3000.0f, 3.0f, 1.8f } };
// s2010: T/S shop, review or forum and maker; cone our estimate
constexpr Mode m_s2010[] {
    { 700.0f, 1.5f, -1.0f }, { 1200.0f, 3.0f, 1.6f }, { 2300.0f, 2.2f, 4.6f }, { 3400.0f, 3.0f, 3.0f } };
// dark12: T/S our estimate; cone our estimate
constexpr Mode m_dark12[] {
    { 420.0f, 1.0f, -1.6f }, { 1150.0f, 2.8f, 1.6f }, { 2350.0f, 2.0f, 5.4f }, { 3500.0f, 3.0f, 3.0f } };
// dark10: T/S our estimate; cone our estimate
constexpr Mode m_dark10[] {
    { 450.0f, 1.0f, -1.8f }, { 1300.0f, 3.0f, 1.5f }, { 2600.0f, 2.0f, 5.6f }, { 3900.0f, 3.0f, 3.2f } };
// xl15: T/S maker; cone closest documented part
constexpr Mode m_xl15[] {
    { 1854.0f, 1.54f, 8.6f }, { 3119.0f, 1.52f, -11.5f }, { 6261.0f, 9.0f, 4.0f } };
// xl10: T/S maker; cone closest documented part
constexpr Mode m_xl10[] {
    { 280.0f, 1.09f, 1.6f }, { 460.0f, 1.17f, -2.6f }, { 973.0f, 3.08f, 0.9f }, { 1757.0f, 1.32f, 10.6f },
    { 2207.0f, 6.65f, -2.2f }, { 4142.0f, 4.28f, 5.2f }, { 6549.0f, 4.67f, -7.6f }, { 10208.0f, 1.49f, 9.3f } };
// eden18: T/S our estimate; cone our estimate
constexpr Mode m_eden18[] {
    { 500.0f, 1.2f, -0.8f }, { 1100.0f, 2.0f, 4.2f }, { 1900.0f, 2.4f, 3.0f } };
// eden10: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_eden10[] {
    { 320.0f, 1.0f, 1.2f }, { 1100.0f, 2.4f, 1.8f }, { 2500.0f, 2.0f, 5.2f }, { 3600.0f, 3.0f, 3.0f } };
// mesa15: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_mesa15[] {
    { 240.0f, 1.0f, 1.6f }, { 700.0f, 1.6f, -1.2f }, { 1500.0f, 1.7f, 5.6f }, { 2300.0f, 3.0f, 2.0f } };
// mesa10: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_mesa10[] {
    { 260.0f, 1.0f, 1.8f }, { 700.0f, 1.6f, -1.4f }, { 1700.0f, 1.7f, 5.6f }, { 2700.0f, 3.0f, 2.4f } };
// b810: T/S maker; cone maker's graph
constexpr Mode m_b810[] {
    { 455.0f, 2.41f, 2.6f }, { 546.0f, 3.05f, -3.5f }, { 1238.0f, 6.8f, 1.5f }, { 2065.0f, 7.11f, -5.1f },
    { 2500.0f, 5.0f, 7.3f }, { 4982.0f, 2.74f, 8.0f }, { 6630.0f, 3.22f, -8.6f }, { 9316.0f, 3.59f, 8.8f } };
// ampeg15: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_ampeg15[] {
    { 600.0f, 1.4f, -1.0f }, { 1500.0f, 1.8f, 5.0f }, { 2400.0f, 3.0f, 2.4f } };
// ampeg10p: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_ampeg10p[] {
    { 500.0f, 1.1f, -1.0f }, { 1150.0f, 3.0f, 2.2f }, { 1900.0f, 2.0f, 6.0f }, { 2900.0f, 3.0f, 2.0f } };
// delta12b: T/S maker; cone maker's graph
constexpr Mode m_delta12b[] {
    { 803.0f, 2.46f, -1.9f }, { 1446.0f, 1.55f, -8.0f }, { 2248.0f, 0.86f, 10.1f }, { 4650.0f, 2.93f, 8.9f },
    { 5936.0f, 2.36f, -10.0f }, { 8137.0f, 2.52f, -7.6f }, { 9526.0f, 6.76f, -7.9f }, { 10500.0f, 2.25f, 6.8f } };
// beta8: T/S maker; cone maker's graph
constexpr Mode m_beta8[] {
    { 280.0f, 3.13f, 0.6f }, { 934.0f, 4.26f, -2.6f }, { 1328.0f, 2.93f, 2.8f }, { 2444.0f, 4.18f, 3.0f },
    { 3458.0f, 3.25f, 4.0f }, { 5093.0f, 3.94f, -3.9f }, { 7660.0f, 4.41f, -5.7f }, { 9078.0f, 3.94f, -6.9f } };
// b15drv: T/S our estimate; cone our estimate
constexpr Mode m_b15drv[] {
    { 500.0f, 1.0f, 1.0f }, { 1100.0f, 2.0f, 2.2f }, { 1900.0f, 1.8f, 4.4f } };
// swr15: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_swr15[] {
    { 450.0f, 1.0f, -1.6f }, { 1700.0f, 1.8f, 4.4f }, { 2700.0f, 3.0f, 3.0f } };
// swr10: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_swr10[] {
    { 420.0f, 1.0f, -2.4f }, { 1100.0f, 2.5f, 1.4f }, { 2900.0f, 1.8f, 5.0f }, { 4300.0f, 3.0f, 2.6f } };
// ebs10: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_ebs10[] {
    { 1000.0f, 2.4f, -1.2f }, { 1700.0f, 2.2f, 3.4f }, { 2700.0f, 2.0f, 5.0f } };
// bn12: T/S maker; cone closest documented part
constexpr Mode m_bn12[] {
    { 803.0f, 2.46f, -1.9f }, { 1446.0f, 1.55f, -8.0f }, { 2248.0f, 0.86f, 10.1f }, { 4650.0f, 2.93f, 8.9f },
    { 5936.0f, 2.36f, -10.0f }, { 8137.0f, 2.52f, -7.6f }, { 9526.0f, 6.76f, -7.9f }, { 10500.0f, 2.25f, 6.8f } };
// ev15: T/S our estimate and closest documented part; cone our estimate
constexpr Mode m_ev15[] {
    { 330.0f, 1.0f, -1.0f }, { 1000.0f, 2.6f, 1.4f }, { 2100.0f, 1.7f, 6.0f }, { 3200.0f, 3.0f, 2.6f } };
// d130: T/S closest documented part and maker; cone our estimate
constexpr Mode m_d130[] {
    { 700.0f, 1.4f, -1.0f }, { 1150.0f, 3.0f, 2.0f }, { 2050.0f, 2.0f, 5.2f }, { 3500.0f, 2.2f, 4.6f } };
// sunn12: T/S our estimate; cone our estimate
constexpr Mode m_sunn12[] {
    { 300.0f, 1.1f, -1.6f }, { 800.0f, 1.2f, 3.6f }, { 1800.0f, 2.0f, 4.0f }, { 2700.0f, 3.0f, 1.8f } };
// sunn18: T/S our estimate; cone our estimate
constexpr Mode m_sunn18[] {
    { 380.0f, 1.2f, 1.6f }, { 850.0f, 2.0f, 4.0f }, { 1350.0f, 2.4f, 2.0f } };
// cv18: T/S our estimate; cone our estimate
constexpr Mode m_cv18[] {
    { 450.0f, 1.2f, 2.0f }, { 950.0f, 2.0f, 4.5f }, { 1500.0f, 2.6f, 3.0f } };
// gen12b: T/S our estimate; cone our estimate
constexpr Mode m_gen12b[] {
    { 900.0f, 2.4f, 0.8f }, { 2000.0f, 2.0f, 4.8f }, { 3000.0f, 3.0f, 2.2f } };

// key, cone area cm2, resonance Hz, resistance ohm, Qms, Qes, Vas l, coil mm, impedance ohm, upper limit Hz, order, modes, origin
constexpr Driver kDrivers[] {
    { "rola69", 217.0, 115.0, 3.2, 7.0, 2.0, 9.0, 25.0, 4.0, 4100.0, 3.2, m_rola69, Origin::estimated },
    { "p8r", 213.8, 135.0, 6.6, 8.67, 3.09, 10.3, 25.0, 8.0, 8300.0, 2.0, m_p8r, Origin::published },
    { "copperhead", 366.1, 105.0, 7.59, 13.27, 1.05, 27.0, 38.0, 8.0, 7260.0, 4.62, m_copperhead, Origin::published },
    { "gen12", 500.0, 88.0, 6.6, 9.0, 0.95, 42.0, 38.0, 8.0, 5300.0, 4.4, m_gen12, Origin::own },
    { "p12r", 490.9, 80.0, 6.05, 13.07, 2.5, 54.0, 25.0, 8.0, 6694.0, 3.41, m_p12r, Origin::published },
    { "p12q", 490.9, 90.5, 5.6, 11.57, 2.46, 39.5, 32.0, 8.0, 3705.0, 3.66, m_p12q, Origin::published },
    { "oxford12", 490.9, 90.0, 6.2, 9.0, 1.6, 38.0, 32.0, 8.0, 4400.0, 4.0, m_oxford12, Origin::estimated },
    { "c12k", 490.9, 115.0, 6.75, 16.4, 0.86, 19.6, 50.0, 8.0, 6486.0, 5.49, m_c12k, Origin::published },
    { "field12", 490.9, 75.0, 6.0, 7.0, 1.1, 60.0, 32.0, 8.0, 3500.0, 3.6, m_field12, Origin::estimated },
    { "evm12l", 500.0, 55.0, 5.4, 4.37, 0.245, 82.9, 63.5, 8.0, 4932.0, 6.48, m_evm12l, Origin::published },
    { "g12m65", 530.9, 75.0, 6.7, 10.2, 1.12, 60.0, 44.5, 8.0, 5357.0, 3.64, m_g12m65, Origin::scaled },
    { "c90", 530.9, 85.0, 6.9, 10.2, 0.8, 46.7, 44.5, 8.0, 3401.0, 2.72, m_c90, Origin::scaled },
    { "blue", 530.9, 75.0, 6.4, 10.2, 0.56, 60.0, 44.5, 8.0, 5448.0, 3.8, m_blue, Origin::scaled },
    { "g12h30", 530.9, 85.0, 6.7, 10.2, 0.63, 46.7, 44.5, 8.0, 5775.0, 3.69, m_g12h30, Origin::scaled },
    { "cl80", 530.9, 85.0, 6.9, 10.2, 0.8, 46.7, 44.5, 8.0, 3401.0, 2.72, m_cl80, Origin::scaled },
    { "g12m25", 530.9, 75.0, 6.7, 10.2, 0.89, 60.0, 44.5, 8.0, 4879.0, 3.51, m_g12m25, Origin::scaled },
    { "c12n", 490.9, 113.0, 6.05, 7.52, 1.18, 22.6, 38.0, 8.0, 6987.0, 8.15, m_c12n, Origin::published },
    { "v30", 530.9, 75.0, 7.3, 10.2, 0.56, 60.0, 44.5, 8.0, 2554.0, 2.4, m_v30, Origin::scaled },
    { "roland12", 490.9, 90.0, 6.8, 8.0, 1.1, 40.0, 38.0, 8.0, 7000.0, 5.0, m_roland12, Origin::estimated },
    { "c12q", 490.9, 87.5, 6.0, 12.95, 2.69, 38.0, 32.0, 8.0, 3540.0, 2.92, m_c12q, Origin::published },
    { "p10r", 330.1, 97.0, 6.68, 14.83, 1.82, 27.4, 25.0, 8.0, 5950.0, 3.11, m_p10r, Origin::published },
    { "hm20", 530.9, 75.0, 6.57, 10.2, 1.41, 60.0, 44.5, 8.0, 4555.0, 2.65, m_hm20, Origin::scaled },
    { "g12t75", 530.9, 85.0, 6.77, 10.2, 1.27, 46.7, 44.5, 8.0, 3693.0, 2.28, m_g12t75, Origin::scaled },
    { "mv70", 530.9, 75.0, 7.3, 10.2, 0.56, 60.0, 44.5, 8.0, 2554.0, 2.4, m_mv70, Origin::scaled },
    { "mg30", 530.9, 85.0, 6.8, 9.0, 1.2, 47.0, 38.0, 8.0, 4600.0, 4.2, m_mg30, Origin::estimated },
    { "h55", 530.9, 55.0, 6.53, 10.2, 0.41, 111.6, 44.5, 8.0, 5262.0, 3.5, m_h55, Origin::scaled },
    { "fane", 511.0, 70.0, 7.56, 10.0, 0.46, 67.9, 44.45, 8.0, 5417.0, 2.56, m_fane, Origin::partly },
    { "gb128", 506.7, 86.0, 6.37, 19.54, 0.67, 43.9, 44.0, 8.0, 5867.0, 4.38, m_gb128, Origin::published },
    { "v128", 519.5, 89.0, 6.37, 11.98, 0.83, 39.4, 44.0, 8.0, 4808.0, 3.06, m_v128, Origin::published },
    { "governor", 519.5, 101.0, 6.81, 11.41, 0.59, 30.1, 44.0, 8.0, 5102.0, 2.41, m_governor, Origin::published },
    { "gen8", 214.0, 125.0, 6.6, 8.0, 1.9, 11.0, 25.0, 8.0, 6500.0, 3.5, m_gen8, Origin::own },
    { "gen10", 335.0, 100.0, 6.6, 9.0, 1.3, 27.0, 32.0, 8.0, 5800.0, 4.0, m_gen10, Origin::own },
    { "gen15b", 856.0, 40.0, 5.8, 6.0, 0.45, 220.0, 64.0, 8.0, 3000.0, 4.6, m_gen15b, Origin::own },
    { "gen18b", 1159.0, 34.0, 5.5, 6.5, 0.42, 360.0, 76.0, 8.0, 1900.0, 4.4, m_gen18b, Origin::own },
    { "gen10b", 345.0, 46.0, 5.8, 5.3, 0.45, 66.0, 51.0, 8.0, 3900.0, 4.6, m_gen10b, Origin::own },
    { "mark10", 346.4, 48.0, 5.8, 4.2, 0.36, 58.0, 50.0, 8.0, 3800.0, 5.0, m_mark10, Origin::estimated },
    { "s2010", 350.0, 46.0, 5.0, 4.16, 0.34, 63.4, 51.0, 8.0, 4500.0, 5.0, m_s2010, Origin::partly },
    { "dark12", 525.0, 36.0, 5.6, 4.5, 0.52, 100.0, 64.0, 8.0, 4300.0, 6.0, m_dark12, Origin::estimated },
    { "dark10", 346.4, 33.0, 5.8, 4.2, 0.5, 70.0, 63.5, 8.0, 4600.0, 6.0, m_dark10, Origin::estimated },
    { "xl15", 855.3, 39.9, 6.66, 12.22, 0.72, 193.2, 63.5, 8.0, 2700.0, 6.0, m_xl15, Origin::partly },
    { "xl10", 346.4, 37.5, 5.8, 6.678, 0.493, 76.9, 50.0, 8.0, 1300.0, 2.0, m_xl10, Origin::partly },
    { "eden18", 1159.0, 33.0, 5.5, 6.0, 0.4, 380.0, 102.0, 8.0, 2500.0, 5.0, m_eden18, Origin::estimated },
    { "eden10", 344.9, 48.0, 5.8, 5.3, 0.45, 65.0, 64.0, 8.0, 4300.0, 5.0, m_eden10, Origin::estimated },
    { "mesa15", 856.0, 38.0, 6.0, 6.0, 0.42, 260.0, 64.0, 8.0, 2900.0, 5.0, m_mesa15, Origin::estimated },
    { "mesa10", 334.5, 42.0, 5.6, 5.4, 0.45, 78.0, 51.0, 8.0, 3600.0, 4.5, m_mesa10, Origin::estimated },
    { "b810", 350.1, 52.0, 27.5, 13.91, 0.68, 66.4, 51.0, 32.0, 4517.0, 4.2, m_b810, Origin::published },
    { "ampeg15", 856.0, 38.0, 6.0, 6.0, 0.5, 240.0, 64.0, 8.0, 3000.0, 5.0, m_ampeg15, Origin::estimated },
    { "ampeg10p", 334.5, 40.0, 5.6, 5.4, 0.46, 80.0, 51.0, 8.0, 3300.0, 4.2, m_ampeg10p, Origin::estimated },
    { "delta12b", 519.5, 58.0, 11.4, 7.04, 0.52, 87.0, 64.0, 16.0, 3852.0, 2.0, m_delta12b, Origin::published },
    { "beta8", 210.0, 65.0, 5.99, 4.95, 0.42, 23.3, 51.0, 8.0, 6104.0, 3.8, m_beta8, Origin::published },
    { "b15drv", 830.0, 48.0, 6.0, 5.0, 0.9, 150.0, 51.0, 8.0, 2600.0, 3.6, m_b15drv, Origin::estimated },
    { "swr15", 856.0, 40.0, 6.0, 6.0, 0.45, 230.0, 64.0, 8.0, 3300.0, 5.0, m_swr15, Origin::estimated },
    { "swr10", 344.9, 40.0, 5.8, 5.3, 0.42, 78.0, 51.0, 8.0, 5200.0, 4.5, m_swr10, Origin::estimated },
    { "ebs10", 344.9, 50.0, 5.8, 5.3, 0.4, 60.0, 51.0, 8.0, 4000.0, 5.0, m_ebs10, Origin::estimated },
    { "bn12", 530.9, 62.1, 5.1, 2.74, 0.361, 50.0, 63.5, 8.0, 3852.0, 2.0, m_bn12, Origin::partly },
    { "ev15", 856.0, 42.0, 5.5, 4.55, 0.3, 210.0, 63.5, 8.0, 4000.0, 5.5, m_ev15, Origin::partly },
    { "d130", 900.0, 40.0, 6.3, 4.0, 0.27, 297.0, 102.0, 8.0, 6200.0, 4.0, m_d130, Origin::partly },
    { "sunn12", 519.5, 55.0, 6.0, 6.0, 0.7, 80.0, 51.0, 8.0, 3400.0, 4.0, m_sunn12, Origin::estimated },
    { "sunn18", 1159.0, 38.0, 5.5, 6.0, 0.6, 300.0, 76.0, 8.0, 1700.0, 3.6, m_sunn18, Origin::estimated },
    { "cv18", 1159.0, 35.0, 5.5, 6.0, 0.4, 330.0, 102.0, 8.0, 1900.0, 4.0, m_cv18, Origin::estimated },
    { "gen12b", 525.0, 45.0, 5.6, 5.0, 0.42, 100.0, 64.0, 8.0, 3700.0, 4.6, m_gen12b, Origin::own }
};
} // namespace

std::span<const Driver> drivers() noexcept { return kDrivers; }

const Driver& driver (std::string_view key)
{
    for (const auto& d : kDrivers) if (key == d.key) return d;
    std::fprintf (stderr, "cab: there is no driver %.*s\n", (int) key.size(), key.data());
    std::abort();
}
} // namespace mr::cab
