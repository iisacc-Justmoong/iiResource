#include <iiResource>
int main() {
    const ii::resource::Resource value{{"installed-resource"},"","",{}};
    auto unresolved = ii::resource::ExternalResourceLocator{}.execute({{"installed-resource"}, false, {}});
    return ii::resource::validate(value)==ii::resource::Error::none && unresolved &&
        unresolved->status==ii::resource::LocateStatus::unknown ? 0 : 1;
}
