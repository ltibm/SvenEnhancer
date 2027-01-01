#include <rest.h>
RestResponse::RestResponse() {
	Body.assign("", 0);
}
RestResponse::~RestResponse() {
    Body.dtor();
}
JValue* RestResponse::GetJsonBody() const {
    if (Body.empty()) return nullptr;
    JValue* jv = new JValue();
    try {
        jv->json = nlohmann::json::parse(Body.c_str(), nullptr, true, true);
        return jv;
    }
    catch (const nlohmann::json::exception&)
    {
    }
    jv->Release();
    return nullptr;
}