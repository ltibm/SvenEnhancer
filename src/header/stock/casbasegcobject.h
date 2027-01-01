#pragma once
class CASBaseRefObject {
public:
    virtual void AddRef();
    virtual void Release();
protected:
    size_t  refCount = 1;
};
class CASBaseGCObject : public CASBaseRefObject {
public:
    virtual void AddRef() override;
    virtual void Release() override;

    virtual void SetGCFlag();
    virtual bool GetGCFlag();
    virtual int GetRefCount();
    virtual void EnumReferences(asIScriptEngine* engine);
    virtual void ReleaseReferences(asIScriptEngine* engine);

    // Release() deletes through this class, so the destructor must be virtual or
    // the members of derived objects are never freed. Keep it last: declaring it
    // earlier would move the other vtable slots.
    virtual ~CASBaseGCObject() = default;

    typedef struct GCRefObject_s {
        void* data;
        asITypeInfo* type;
        bool value;
    } GCRefObject;
};