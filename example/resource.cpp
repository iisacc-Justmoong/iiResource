#include <iiResource/Resource.h>

int main() {
    const ii::resource::Resource resource{{"example-resource"},"Example","",{}};
    return ii::resource::validate(resource)==ii::resource::Error::none ? 0 : 1;
}
