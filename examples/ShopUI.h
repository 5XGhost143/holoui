#pragma once

#include "HoloUI.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace holo_shop {
constexpr float kDefaultDeltaTime = 1.0f / 60.0f;
constexpr float kMinDeltaTime = 0.0001f;
constexpr float kMaxDeltaTime = 0.1f;

struct ProductItem {
    int id = 0;
    std::string_view title;
    std::string_view subtitle;
    std::string_view category;
    std::string_view badgeText;
    holo::BadgeVariant badgeVariant = holo::BadgeVariant::Warning;
    float price = 0.0f;
    float originalPrice = 0.0f;
    float rating = 4.8f;
    int reviewCount = 120;
    std::string_view svgArt;
    std::string_view specKeyA;
    std::string_view specValA;
    std::string_view specKeyB;
    std::string_view specValB;
    std::string_view specKeyC;
    std::string_view specValC;
};

struct CartLine {
    int productId = 0;
    int quantity = 1;
};

struct ShopState {
    int width = 1280;
    int height = 720;
    bool isMinimized = false;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    uint16_t pendingHighSurrogate = 0;
    holo::Context* ui = nullptr;
    void* hwndForHost = nullptr;

    std::string searchQuery;
    int selectedCategory = 0;
    int sortMode = 0;
    bool cartOpen = false;
    bool checkoutModalOpen = false;
    int detailProductId = -1;
    bool detailModalOpen = false;
    float detailQty = 1.0f;
    int selectedEdition = 0;
    std::string promoCode;
    bool promoApplied = false;
    bool newsletterSubscribed = false;
    std::vector<int> wishlistIds;
    std::vector<CartLine> cart;
    std::vector<ProductItem> catalog;
    int ordersPlaced = 0;
};

inline bool containsIgnoreCase(std::string_view text, std::string_view query) {
    if (query.empty()) {
        return true;
    }
    if (text.size() < query.size()) {
        return false;
    }
    for (size_t i = 0; i + query.size() <= text.size(); i++) {
        bool match = true;
        for (size_t j = 0; j < query.size(); j++) {
            const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i + j])));
            const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(query[j])));
            if (a != b) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

inline std::string formatMoney(float amount) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "$%.2f", static_cast<double>(amount));
    return std::string(buf);
}

inline void initCatalog(ShopState& state) {
    state.catalog = {
        {
            1,
            "Ember Pro Wireless ANC",
            "Lossless 2.4GHz + BT 5.4, 55h Battery",
            "Audio",
            "-35%",
            holo::BadgeVariant::Warning,
            189.0f,
            289.0f,
            4.9f,
            412,
            "<svg viewBox=\"0 0 80 60\">"
            "<circle cx=\"40\" cy=\"30\" r=\"18\" fill=\"none\" stroke=\"#ff6a00\" stroke-width=\"4\"/>"
            "<rect x=\"18\" y=\"25\" width=\"9\" height=\"18\" fill=\"#f8fafc\"/>"
            "<rect x=\"53\" y=\"25\" width=\"9\" height=\"18\" fill=\"#ff6a00\"/>"
            "</svg>",
            "Drivers", "45mm Beryllium",
            "Latency", "12ms Low-Delay",
            "Weight", "268g Carbon"
        },
        {
            2,
            "Obsidian 75 Hall-Effect",
            "Rapid-Trigger Magnetic Switches, CNC Aluminum",
            "Keyboards",
            "HOT",
            holo::BadgeVariant::Danger,
            169.0f,
            199.0f,
            4.8f,
            287,
            "<svg viewBox=\"0 0 80 60\">"
            "<rect x=\"10\" y=\"18\" width=\"60\" height=\"24\" fill=\"#23232c\" "
            "stroke=\"#ff6a00\" stroke-width=\"2\"/>"
            "<rect x=\"14\" y=\"22\" width=\"8\" height=\"6\" fill=\"#ff6a00\"/>"
            "<rect x=\"25\" y=\"22\" width=\"30\" height=\"6\" fill=\"#f8fafc\"/>"
            "<rect x=\"58\" y=\"22\" width=\"8\" height=\"6\" fill=\"#ff6a00\"/>"
            "<rect x=\"20\" y=\"31\" width=\"40\" height=\"6\" fill=\"#3f3f4e\"/>"
            "</svg>",
            "Actuation", "0.1mm - 4.0mm",
            "Polling", "8000 Hz USB-C",
            "Chassis", "6063 Anodized"
        },
        {
            3,
            "Solaris 32\" 4K OLED",
            "240Hz QD-OLED, 0.03ms GtG, HDR TrueBlack 400",
            "Monitors",
            "NEW",
            holo::BadgeVariant::Success,
            899.0f,
            1049.0f,
            4.9f,
            154,
            "<svg viewBox=\"0 0 80 60\">"
            "<rect x=\"12\" y=\"10\" width=\"56\" height=\"34\" fill=\"#1c1410\" "
            "stroke=\"#ff6a00\" stroke-width=\"2.5\"/>"
            "<circle cx=\"40\" cy=\"27\" r=\"9\" fill=\"#ff6a00\"/>"
            "<rect x=\"36\" y=\"44\" width=\"8\" height=\"6\" fill=\"#9ca3af\"/>"
            "<rect x=\"24\" y=\"50\" width=\"32\" height=\"3\" fill=\"#f8fafc\"/>"
            "</svg>",
            "Panel", "3840x2160 QD-OLED",
            "Refresh", "240Hz Adaptive",
            "Color", "99% DCI-P3"
        },
        {
            4,
            "Vortex RTX 5080 Ember OC",
            "16GB GDDR7, Vapor Chamber Triple-Fan",
            "Components",
            "DROP",
            holo::BadgeVariant::Warning,
            1099.0f,
            1199.0f,
            4.9f,
            96,
            "<svg viewBox=\"0 0 80 60\">"
            "<rect x=\"8\" y=\"16\" width=\"64\" height=\"28\" fill=\"#202028\" "
            "stroke=\"#f8fafc\" stroke-width=\"2\"/>"
            "<circle cx=\"24\" cy=\"30\" r=\"8\" fill=\"none\" stroke=\"#ff6a00\" stroke-width=\"3\"/>"
            "<circle cx=\"44\" cy=\"30\" r=\"8\" fill=\"none\" stroke=\"#ff6a00\" stroke-width=\"3\"/>"
            "<rect x=\"57\" y=\"21\" width=\"10\" height=\"18\" fill=\"#ff6a00\"/>"
            "</svg>",
            "Memory", "16 GB GDDR7",
            "Boost", "2760 MHz OC",
            "Power", "320W 16-Pin"
        },
        {
            5,
            "Apex Carbon Mouse 4K",
            "39g Forged Shell, PAW3950 Optical Sensor",
            "Accessories",
            "-20%",
            holo::BadgeVariant::Warning,
            119.0f,
            149.0f,
            4.7f,
            531,
            "<svg viewBox=\"0 0 80 60\">"
            "<ellipse cx=\"40\" cy=\"31\" rx=\"13\" ry=\"20\" fill=\"#24242d\" "
            "stroke=\"#ff6a00\" stroke-width=\"2.5\"/>"
            "<rect x=\"38\" y=\"15\" width=\"4\" height=\"9\" fill=\"#ff6a00\"/>"
            "<line x1=\"28\" y1=\"28\" x2=\"52\" y2=\"28\" stroke=\"#3f3f4e\" stroke-width=\"2\"/>"
            "</svg>",
            "Sensor", "30,000 DPI",
            "Polling", "4000 Hz Wireless",
            "Mass", "39 Grams"
        },
        {
            6,
            "Studio DAC & Amp X1",
            "Dual ESS Sabre, Balanced XLR + 4.4mm Pentaconn",
            "Audio",
            "PRO",
            holo::BadgeVariant::Neutral,
            279.0f,
            329.0f,
            4.9f,
            118,
            "<svg viewBox=\"0 0 80 60\">"
            "<rect x=\"12\" y=\"18\" width=\"56\" height=\"24\" fill=\"#1f1f27\" "
            "stroke=\"#9ca3af\" stroke-width=\"2\"/>"
            "<circle cx=\"52\" cy=\"30\" r=\"8\" fill=\"#ff6a00\"/>"
            "<circle cx=\"25\" cy=\"30\" r=\"4\" fill=\"#f8fafc\"/>"
            "<circle cx=\"36\" cy=\"30\" r=\"3\" fill=\"#ff6a00\"/>"
            "</svg>",
            "Output", "3200 mW @ 32 Ohm",
            "SNR", "131 dB Balanced",
            "Inputs", "USB-C / Optical"
        },
        {
            7,
            "Ember Coiled Aviator Cable",
            "Double-Sleeved Techflex, Gold-Plated GX16",
            "Accessories",
            "SAVE",
            holo::BadgeVariant::Success,
            39.0f,
            54.0f,
            4.6f,
            640,
            "<svg viewBox=\"0 0 80 60\">"
            "<polyline points=\"12,30 22,20 28,40 34,20 40,40 46,20 52,40 68,30\" "
            "fill=\"none\" stroke=\"#ff6a00\" stroke-width=\"3.5\"/>"
            "<rect x=\"54\" y=\"25\" width=\"8\" height=\"10\" fill=\"#f8fafc\"/>"
            "</svg>",
            "Length", "1.8m Total",
            "Connector", "GX16 CNC",
            "Color", "Ember / Matte Black"
        },
        {
            8,
            "Titan Dual-Arm VESA Mount",
            "Gas-Spring Cast Aluminum up to 18 kg/Arm",
            "Monitors",
            "BEST",
            holo::BadgeVariant::Accent,
            139.0f,
            179.0f,
            4.8f,
            209,
            "<svg viewBox=\"0 0 80 60\">"
            "<line x1=\"40\" y1=\"48\" x2=\"22\" y2=\"24\" stroke=\"#f8fafc\" stroke-width=\"4\"/>"
            "<line x1=\"40\" y1=\"48\" x2=\"58\" y2=\"24\" stroke=\"#ff6a00\" stroke-width=\"4\"/>"
            "<circle cx=\"40\" cy=\"48\" r=\"5\" fill=\"#ff6a00\"/>"
            "<rect x=\"14\" y=\"14\" width=\"16\" height=\"12\" fill=\"#2a2a35\"/>"
            "<rect x=\"50\" y=\"14\" width=\"16\" height=\"12\" fill=\"#2a2a35\"/>"
            "</svg>",
            "Load", "2 x 18 kg Max",
            "VESA", "75x75 / 100x100",
            "Routing", "Internal Channels"
        }
    };
    state.cart.push_back(CartLine{1, 1});
    state.cart.push_back(CartLine{5, 1});
}

inline void applyBlackOrangeTheme(holo::Context& ui) {
    ui.setTheme(holo::Theme::Dark);
    ui.setVar("bg", "#09090c");
    ui.setVar("surface", "#111116");
    ui.setVar("surface-elevated", "#1a1a22");
    ui.setVar("border", "#2a2a35");
    ui.setVar("accent", "#ff6a00");
    ui.setVar("accent-hover", "#ff852a");
    ui.setVar("accent-muted", "#2b1608");
    ui.setVar("text", "#f8fafc");
    ui.setVar("text-muted", "#9ca3af");
    ui.setVar("success", "#22c55e");
    ui.setVar("warning", "#ff9500");
    ui.setVar("error", "#ef4444");
    ui.setVar("radius", 10);
}

inline const ProductItem* findProduct(const ShopState& state, int id) {
    for (const ProductItem& item : state.catalog) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

inline bool isWishlisted(const ShopState& state, int id) {
    return std::find(state.wishlistIds.begin(), state.wishlistIds.end(), id) != state.wishlistIds.end();
}

inline void toggleWishlist(ShopState& state, int id) {
    const auto it = std::find(state.wishlistIds.begin(), state.wishlistIds.end(), id);
    if (it != state.wishlistIds.end()) {
        state.wishlistIds.erase(it);
        holo::toastInfo("Removed from Wishlist");
    } else {
        state.wishlistIds.push_back(id);
        holo::toastSuccess("Saved to Wishlist");
    }
}

inline void addToCart(ShopState& state, int productId, int qty = 1) {
    for (CartLine& line : state.cart) {
        if (line.productId == productId) {
            line.quantity += qty;
            holo::toastSuccess("Cart Updated", "Added quantity to your cart.");
            return;
        }
    }
    state.cart.push_back(CartLine{productId, std::max(1, qty)});
    if (const ProductItem* p = findProduct(state, productId)) {
        holo::toastSuccess("Added to Cart", p->title);
    }
}

inline int totalCartCount(const ShopState& state) {
    int count = 0;
    for (const CartLine& line : state.cart) {
        count += line.quantity;
    }
    return count;
}

inline float cartSubtotal(const ShopState& state) {
    float sum = 0.0f;
    for (const CartLine& line : state.cart) {
        if (const ProductItem* p = findProduct(state, line.productId)) {
            sum += p->price * static_cast<float>(line.quantity);
        }
    }
    return sum;
}

inline void buildShopUI(holo::Context& ui, ShopState& state, float deltaTime) {
    const float w = static_cast<float>(state.width);
    const float h = static_cast<float>(state.height);
    ui.beginFrame(w, h, state.mouseX, state.mouseY, state.mouseDown, deltaTime);

    const holo::Style orangeBtnStyle = holo::style()
        .padding(8, 14)
        .radius(8)
        .background(holo::linearGradient(135.0f, "#ff6a00", "#ff3d00"))
        .color("#ffffff")
        .fontWeight(600)
        .borderWidth(0.0f)
        .cursor(holo::Pointer)
        .hover(holo::style().scale(1.02f).background(holo::linearGradient(135.0f, "#ff852a", "#ff5500")))
        .active(holo::style().scale(0.97f))
        .transition(0.14f, holo::EaseOut);

    const holo::Style subtleBtnStyle = holo::style()
        .padding(7, 12)
        .radius(8)
        .background(holo::var("surface-elevated"))
        .border(1.0f, holo::var("border"))
        .color(holo::var("text"))
        .cursor(holo::Pointer)
        .hover(holo::style().borderColor(holo::var("accent")));

    holo::box(holo::style()
        .size(holo::percent(100))
        .flex(holo::Column)
        .background(holo::var("bg")));

    holo::beginTitleBar(
        "EMBER MARKET  //  PRO GEAR",
        holo::TitleBarStylePreset::Windows,
        nullptr,
        holo::style()
            .height(46)
            .background("#0c0c10")
            .borderBottom(1.0f, "#261a10")
            .padding(0, 12));
    holo::textInput(
        "Search GPUs, OLEDs, Keyboards...",
        state.searchQuery,
        holo::style()
            .width(holo::clamp(140, holo::percent(42), 340))
            .minWidth(120)
            .height(30)
            .minHeight(30)
            .padding(4, 10)
            .fontSize(13)
            .background("#14141a")
            .borderColor("#2a2a35")
            .focus(holo::style().borderColor("#ff6a00")));
    const int itemCount = totalCartCount(state);
    std::string cartLabel = "Cart (" + std::to_string(itemCount) + ")";
    if (holo::button(cartLabel, orangeBtnStyle.padding(5, 14).fontSize(12).shrink(0.0f))) {
        state.cartOpen = !state.cartOpen;
    }
    holo::endTitleBar();

    holo::box(holo::style()
        .width(holo::percent(100))
        .shrink(0.0f)
        .padding(10, 20)
        .background("#0e0e13")
        .borderBottom(1.0f, holo::var("border"))
        .flex(holo::Row)
        .justify(holo::SpaceBetween)
        .align(holo::Center)
        .gap(12)
        .wrap(true));

    static constexpr std::string_view kCategories[] = {
        "All", "Audio", "Keyboards", "Monitors", "Components", "Accessories"
    };
    holo::box(holo::style().flex(holo::Row).gap(6).align(holo::Center).wrap(true));
    for (int i = 0; i < 6; i++) {
        const bool active = (state.selectedCategory == i);
        const holo::Style pillStyle = active
            ? holo::style()
                .padding(6, 12)
                .roundedFull()
                .background("#ff6a00")
                .insetRing(1.0f, holo::rgba(255, 255, 255, 0.25f))
                .color("#ffffff")
                .fontSize(12)
                .fontWeight(600)
                .textBoxTrim(true)
                .borderWidth(0.0f)
            : holo::style()
                .padding(6, 12)
                .roundedFull()
                .background("#16161d")
                .border(1.0f, "#2a2a35")
                .color("#9ca3af")
                .fontSize(12)
                .textBoxTrim(true)
                .hover(holo::style().borderColor("#ff6a00").color("#f8fafc"));
        if (holo::button(kCategories[i], pillStyle)) {
            state.selectedCategory = i;
        }
    }
    holo::end();

    holo::box(holo::style().flex(holo::Row).gap(10).align(holo::Center).wrap(true));
    static constexpr std::string_view kSortModes[] = {
        "Featured", "Price: Low to High", "Price: High to Low", "Top Rated"
    };
    holo::select(
        "Sort",
        state.sortMode,
        kSortModes,
        holo::style().width(175).minHeight(30).padding(4, 10).fontSize(12));
    if (state.ordersPlaced > 0) {
        holo::badge(
            "Orders: " + std::to_string(state.ordersPlaced),
            holo::BadgeVariant::Success);
    }
    if (ui.uiDevMode() && holo::button(
            "Debug [F12]",
            subtleBtnStyle.padding(5, 10).fontSize(11))) {
        ui.devToolsState().open = !ui.devToolsState().open;
    }
    holo::end();
    holo::end();

    holo::scrollArea(holo::style()
        .width(holo::percent(100))
        .grow(1.0f)
        .padding(20)
        .overflowY(holo::Scroll)
        .overflowX(holo::Hidden)
        .scrollbarWidth(10.0f));

    holo::box(holo::style()
        .width(holo::percent(100))
        .maxWidth(1360)
        .margin(0, holo::Auto)
        .flex(holo::Column)
        .gap(18));

    holo::box(holo::style()
        .width(holo::percent(100))
        .padding(22)
        .radius(14)
        .background(holo::linearGradient(
            135.0f,
            "#111116",
            "#1a110a",
            "#2d1405",
            0.60f))
        .border(1.0f, "#ff6a00")
        .insetRing(1.0f, holo::rgba(255, 160, 80, 0.25f))
        .flex(holo::Row)
        .justify(holo::SpaceBetween)
        .align(holo::Center)
        .gap(16)
        .wrap(true)
        .shadow(0.0f, 8.0f, 20.0f, holo::rgba(0, 0, 0, 0.50f)));
    holo::box(holo::style().flex(holo::Column).gap(6).minWidth(240).grow(1.0f).shrink(1.0f));
    holo::box(holo::style().flex(holo::Row).gap(8).align(holo::Center));
    holo::badge("FLASH DROP", holo::BadgeVariant::Warning);
    holo::text("CODE: EMBER20 FOR EXTRA 20% OFF", holo::style().fontSize(12).fontWeight(700).color("#ffb37a"));
    holo::end();
    holo::text(
        "Midnight Obsidian Hardware Collection",
        holo::style().fontSize(22).fontWeight(700).color("#ffffff"));
    holo::text(
        "Custom black-anodized peripherals, 240Hz OLED panels, and lossless wireless audio — same-day dispatch.",
        holo::style().fontSize(13).color("#e5e7eb").wrap(true));
    holo::end();
    if (holo::button("Apply EMBER20 Promo", orangeBtnStyle.padding(10, 18))) {
        state.promoCode = "EMBER20";
        state.promoApplied = true;
        state.cartOpen = true;
        holo::toastSuccess("Promo Activated", "20% off applied to your cart.");
    }
    holo::end();

    std::vector<const ProductItem*> visible;
    for (const ProductItem& p : state.catalog) {
        if (state.selectedCategory != 0 && p.category != kCategories[state.selectedCategory]) {
            continue;
        }
        if (!containsIgnoreCase(p.title, state.searchQuery) &&
            !containsIgnoreCase(p.subtitle, state.searchQuery) &&
            !containsIgnoreCase(p.category, state.searchQuery)) {
            continue;
        }
        visible.push_back(&p);
    }
    if (state.sortMode == 1) {
        std::sort(visible.begin(), visible.end(), [](const ProductItem* a, const ProductItem* b) {
            return a->price < b->price;
        });
    } else if (state.sortMode == 2) {
        std::sort(visible.begin(), visible.end(), [](const ProductItem* a, const ProductItem* b) {
            return a->price > b->price;
        });
    } else if (state.sortMode == 3) {
        std::sort(visible.begin(), visible.end(), [](const ProductItem* a, const ProductItem* b) {
            return a->rating > b->rating;
        });
    }

    if (visible.empty()) {
        holo::box(holo::style()
            .width(holo::percent(100))
            .padding(32)
            .radius(12)
            .background(holo::var("surface"))
            .border(1.0f, holo::var("border"))
            .align(holo::Center)
            .justify(holo::Center)
            .gap(10));
        holo::text("No matching gear found.", holo::style().fontSize(16).fontWeight(600));
        if (holo::button("Clear Filters", orangeBtnStyle)) {
            state.searchQuery.clear();
            state.selectedCategory = 0;
        }
        holo::end();
    } else {
        holo::box(holo::style()
            .width(holo::percent(100))
            .grid(holo::repeat(holo::AutoFill, holo::minmax(240.0f, holo::fr(1.0f))))
            .gap(16));

        for (const ProductItem* item : visible) {
            ui.pushId(static_cast<uint64_t>(item->id));
            holo::box(holo::style()
                .padding(14)
                .radius(12)
                .background(holo::var("surface"))
                .border(1.0f, holo::var("border"))
                .flex(holo::Column)
                .gap(10)
                .hover(holo::style()
                    .borderColor("#ff6a00")
                    .translateY(-2.0f)
                    .insetRing(1.0f, holo::rgba(255, 106, 0, 0.28f)))
                .transition(0.16f, holo::EaseOut));

            holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).justify(holo::SpaceBetween));
            holo::badge(item->badgeText, item->badgeVariant);
            const bool wished = isWishlisted(state, item->id);
            if (holo::button(
                    wished ? "Saved##wish" : "Save##wish",
                    wished
                        ? orangeBtnStyle.padding(3, 8).fontSize(11)
                        : subtleBtnStyle.padding(3, 8).fontSize(11))) {
                toggleWishlist(state, item->id);
            }
            holo::end();

            holo::box(holo::style()
                .width(holo::percent(100))
                .height(110)
                .radius(8)
                .background("#0c0c10")
                .border(1.0f, "#20202a")
                .align(holo::Center)
                .justify(holo::Center));
            holo::svgImageFromMemory(item->svgArt, holo::Vec2(96.0f, 72.0f));
            holo::end();

            holo::text(item->category, holo::style().fontSize(11).fontWeight(600).color("#ff852a"));
            if (holo::textLink(
                    item->title,
                    holo::style().fontSize(15).fontWeight(700).color("#f8fafc"))) {
                state.detailProductId = item->id;
                state.detailQty = 1.0f;
                state.detailModalOpen = true;
            }
            holo::text(item->subtitle, holo::style().fontSize(12).color("#9ca3af").wrap(true).lineClamp(2));

            char ratingBuf[40]{};
            std::snprintf(
                ratingBuf,
                sizeof(ratingBuf),
                "%.1f / 5.0  (%d reviews)",
                static_cast<double>(item->rating),
                item->reviewCount);
            holo::text(ratingBuf, holo::style().fontSize(11).color("#fbbf24"));

            holo::box(holo::style().grow(1.0f));
            holo::end();

            holo::box(holo::style()
                .width(holo::percent(100))
                .flex(holo::Row)
                .justify(holo::SpaceBetween)
                .align(holo::Center)
                .marginTop(4));
            holo::box(holo::style().flex(holo::Column).gap(1));
            holo::text(
                formatMoney(item->price),
                holo::style().fontSize(18).fontWeight(700).color("#ff6a00").tabularNums(true));
            holo::text(
                formatMoney(item->originalPrice),
                holo::style()
                    .fontSize(11)
                    .color("#6b7280")
                    .textDecoration(holo::LineThrough)
                    .textDecorationColor("#ef4444")
                    .tabularNums(true));
            holo::end();

            if (holo::button("Add to Cart", orangeBtnStyle.padding(7, 12).fontSize(12))) {
                addToCart(state, item->id, 1);
            }
            holo::end();

            holo::end();
            ui.popId();
        }
        holo::end();
    }

    holo::box(holo::style()
        .width(holo::percent(100))
        .padding(14, 18)
        .radius(10)
        .background("#111116")
        .border(1.0f, "#23232c")
        .flex(holo::Row)
        .justify(holo::SpaceBetween)
        .align(holo::Center)
        .gap(12)
        .wrap(true));
    holo::text(
        "EMBER MARKET  -  Free express shipping on orders over $150  |  30-day returns",
        holo::style().fontSize(12).color("#9ca3af").wrap(true).shrink(1.0f));
    holo::checkbox(
        "VIP Drop Alerts",
        state.newsletterSubscribed,
        holo::style().fontSize(12).shrink(0.0f));
    holo::end();

    holo::end();
    holo::end();

    if (holo::beginDrawer("##CartDrawer", state.cartOpen, holo::DrawerSide::Right,
            holo::style().width(370).background("#101015").borderLeft(1.0f, "#ff6a00"))) {
        holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).justify(holo::SpaceBetween));
        holo::text("Your Cart", holo::style().fontSize(18).fontWeight(700).color("#ff6a00"));
        if (holo::button("Close", subtleBtnStyle.padding(4, 10).fontSize(12))) {
            state.cartOpen = false;
        }
        holo::end();
        holo::separator();

        if (state.cart.empty()) {
            holo::text("Your cart is empty.", holo::style().fontSize(14).color("#9ca3af"));
        } else {
            holo::scrollArea(holo::style()
                .width(holo::percent(100))
                .grow(1.0f)
                .gap(10)
                .overflowY(holo::Scroll)
                .overflowX(holo::Hidden)
                .paddingRight(14.0f));
            int removeIndex = -1;
            for (int i = 0; i < static_cast<int>(state.cart.size()); i++) {
                CartLine& line = state.cart[static_cast<size_t>(i)];
                const ProductItem* prod = findProduct(state, line.productId);
                if (prod == nullptr) {
                    continue;
                }
                ui.pushId(static_cast<uint64_t>(line.productId + 9000));
                holo::box(holo::style()
                    .width(holo::percent(100))
                    .padding(10)
                    .radius(8)
                    .background("#17171f")
                    .border(1.0f, "#282834")
                    .flex(holo::Column)
                    .gap(6));
                holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).justify(holo::SpaceBetween));
                holo::text(prod->title, holo::style().fontSize(13).fontWeight(600));
                holo::text(
                    formatMoney(prod->price * static_cast<float>(line.quantity)),
                    holo::style().fontSize(13).fontWeight(700).color("#ff6a00").tabularNums(true));
                holo::end();

                holo::box(holo::style().flex(holo::Row).align(holo::Center).gap(6));
                if (holo::button("-##dec", subtleBtnStyle.padding(2, 8).fontSize(12))) {
                    line.quantity -= 1;
                    if (line.quantity <= 0) {
                        removeIndex = i;
                    }
                }
                holo::text(
                    std::to_string(line.quantity),
                    holo::style().fontSize(13).tabularNums(true));
                if (holo::button("+##inc", subtleBtnStyle.padding(2, 8).fontSize(12))) {
                    line.quantity += 1;
                }
                if (holo::button("Remove", subtleBtnStyle.padding(2, 8).fontSize(11).color("#ef4444"))) {
                    removeIndex = i;
                }
                holo::end();
                holo::end();
                ui.popId();
            }
            if (removeIndex >= 0) {
                state.cart.erase(state.cart.begin() + removeIndex);
            }
            holo::end();

            holo::separator();
            holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).gap(8).align(holo::Center));
            holo::textInput(
                "Promo (EMBER20)",
                state.promoCode,
                holo::style().grow(1.0f).height(34).fontSize(13));
            if (holo::button("Apply", subtleBtnStyle.padding(6, 10).fontSize(12))) {
                state.promoApplied = (state.promoCode == "EMBER20" || state.promoCode == "ember20");
                if (state.promoApplied) {
                    holo::toastSuccess("EMBER20 Applied", "20% discount active.");
                } else {
                    holo::toastWarning("Invalid Code", "Try EMBER20 for 20% off.");
                }
            }
            holo::end();

            const float sub = cartSubtotal(state);
            const float discount = state.promoApplied ? sub * 0.20f : 0.0f;
            const float shipping = (sub - discount) >= 150.0f ? 0.0f : 12.0f;
            const float total = std::max(0.0f, sub - discount + shipping);

            holo::keyValueRow("Subtotal", formatMoney(sub));
            if (discount > 0.0f) {
                holo::keyValueRow("Promo (20%)", "-" + formatMoney(discount), holo::style().color("#22c55e"));
            }
            holo::keyValueRow("Shipping", shipping == 0.0f ? "FREE" : formatMoney(shipping));
            holo::keyValueRow(
                "Total",
                formatMoney(total),
                holo::style().borderTop(1.0f, "#2a2a35").padding(6, 0));

            if (holo::button("Checkout Now", orangeBtnStyle.width(holo::percent(100)).padding(10, 14))) {
                state.cartOpen = false;
                state.checkoutModalOpen = true;
            }
        }
        holo::endDrawer();
    }

    if (const ProductItem* detail = findProduct(state, state.detailProductId)) {
        if (holo::beginModal("ProductDetail", state.detailModalOpen,
                holo::style().width(460).background("#121218").border(1.0f, "#ff6a00").gap(12))) {
            holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).justify(holo::SpaceBetween));
            holo::badge(detail->category, holo::BadgeVariant::Warning);
            holo::text(formatMoney(detail->price), holo::style().fontSize(20).fontWeight(700).color("#ff6a00"));
            holo::end();
            holo::text(detail->title, holo::style().fontSize(19).fontWeight(700));
            holo::text(detail->subtitle, holo::style().fontSize(13).color("#9ca3af").wrap(true));

            holo::beginSection("Technical Specifications");
            holo::keyValueRow(detail->specKeyA, detail->specValA);
            holo::keyValueRow(detail->specKeyB, detail->specValB);
            holo::keyValueRow(detail->specKeyC, detail->specValC);
            holo::endSection();

            static constexpr std::string_view kEditions[] = {"Stealth Black", "Ember Orange"};
            holo::segmentedControl("Edition", state.selectedEdition, kEditions);
            holo::numberInput("Qty", state.detailQty, 1.0f, 20.0f, 1.0f);

            holo::box(holo::style().width(holo::percent(100)).flex(holo::Row).justify(holo::End).gap(8));
            if (holo::button("Close", subtleBtnStyle)) {
                state.detailModalOpen = false;
            }
            if (holo::button("Add to Cart", orangeBtnStyle)) {
                addToCart(state, detail->id, static_cast<int>(state.detailQty));
                state.detailModalOpen = false;
            }
            holo::end();
            holo::endModal();
        }
    }

    if (holo::confirmDialog(
            "CheckoutConfirm",
            state.checkoutModalOpen,
            "Complete Order?",
            "Confirm fake demo order placement for your Ember Market cart.",
            "Place Order",
            "Cancel")) {
        state.cart.clear();
        state.promoApplied = false;
        state.ordersPlaced += 1;
        holo::toastSuccess("Order Confirmed", "Your fake hardware drop is on the way!");
    }

    holo::devDebuggerOverlay();
    holo::end();
    ui.endFrame();
}
}
