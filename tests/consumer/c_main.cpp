#include <iiResource>

int main() {
    iiresource_locator_request input{"installed", 0, nullptr, 0};
    iiresource_locator_result output{};
    return iiresource_locate_external(&input, &output, nullptr, 0) == 0 && output.status == IIRESOURCE_LOCATE_UNKNOWN ? 0 : 1;
}
