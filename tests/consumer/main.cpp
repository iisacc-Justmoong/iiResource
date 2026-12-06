#include <iiResource>
int main() {
    const ii::resource::Resource value{{"installed-resource"},"","",{}};
    auto unresolved = ii::resource::ExternalResourceLocator{}.execute({{"installed-resource"}, false, {}});
    ii::resource::CachePurgeTarget history{"history", "document", "h1", "history", {},
        ii::resource::PurgeEligibility::permitted, {}};
    ii::resource::CachePurgeTarget other{"clipboard", "shell", "c1", "clipboard", {},
        ii::resource::PurgeEligibility::permitted, {}};
    ii::resource::ResourceRegistrySnapshot registry{"app", "life", 1, true, true, {history, other}};
    auto selected = ii::resource::SelectedPurgeCoordinator{}.execute({"job", {}, {"history"}, {}, registry});
    return ii::resource::validate(value)==ii::resource::Error::none && unresolved &&
        unresolved->status==ii::resource::LocateStatus::unknown && selected &&
        selected->decisions[0].outcome==ii::resource::PurgeOutcome::pending &&
        selected->decisions[1].outcome==ii::resource::PurgeOutcome::not_selected ? 0 : 1;
}
