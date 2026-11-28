#pragma once
#include <reflectable.hpp>
#include <fstream>

namespace Engine {
    class IResource;
}

namespace Engine::Serialise {

    constexpr uint8_t parser_ignoredCharsLen = 6;
    constexpr std::array<char, parser_ignoredCharsLen> parser_ignoredChars{ '=', '[', ']', '{', '}', ',' };

    class Parser {
    private:

        // this parser's current source
        std::string m_src;
        // cursor position within the parser source
        size_t m_pos = 0;

        // skip over whitespace
        void skipWhitepsace();

    public:

        explicit Parser(std::string source) : m_src(std::move(source)) {};

        // are we at the end of the file?
        bool isEOF();

        // is the current char C?
        bool isChar(char c);

        bool matchKeyword(std::string_view kw);

        void expectChar(char c);

        std::string getIdentifier();

        bool isCharIgnored(char c);

        std::string getString();

        double getNum();

        size_t const getPosition() const { return m_pos; }

        void skip();

        void skipToCloseVector();
    };

    // utility to get an asset path from a shared_ptr that may potentially be a resource.
    // see a registerResourcePtrType to see how this works
    using SmartPtrExtractor =
        std::function<IResource*(const void* ptrAddr)>;

    // utility to load / set smart pointer types
    using SmartPtrLoader    = std::function<void(void* ptrAddr, const std::string& metaRcPath)>;
    using SmartPtrSetter    = std::function<void(void* fieldPtr, Reflection::IReflectable* instance)>;

    // map of smart ptr extractor functions
    std::unordered_map<std::string, SmartPtrExtractor>& smartPtrPathExtMap();

    // map of smart ptr loader functions
    std::unordered_map<std::string, SmartPtrLoader>& smartPtrLoaderMap();

    // map of smart ptr setter functions
    std::unordered_map<std::string, SmartPtrSetter>& smartPtrSetterMap();

    // register a resource type (usage: Engine::Serialise::registerResourcePtrType<MyResource>("MyResource"))
    template <typename T>
    void registerSharedPtrType_Extractor(std::string typeName) {
        smartPtrPathExtMap()[typeName] =
            [](const void* addr) -> IResource* {
                const auto& ptr =
                    *static_cast<const std::shared_ptr<T>*>(addr);
                return ptr ? static_cast<IResource*>(ptr.get()) : nullptr;
            };
    }

    // same for weak ptrs
    template <typename T>
    void registerWeakPtrType_Extractor(std::string typeName) {
        smartPtrPathExtMap()[typeName] =
            [](const void* addr) -> IResource* {
                const auto& weakPtr =
                    *static_cast<const std::weak_ptr<T>*>(addr);
                auto ptr = weakPtr.lock();
                return ptr ? static_cast<IResource*>(ptr.get()) : nullptr;
            };
    }

    // and unique ptrs 
    template <typename T>
    void registerUniquePtrType_Extractor(std::string typeName) {
        smartPtrPathExtMap()[typeName] =
            [](const void* addr) -> IResource* {
                const auto& ptr =
                    *static_cast<const std::unique_ptr<T>*>(addr);
                return ptr ? static_cast<IResource*>(ptr.get()) : nullptr;
            };
    }

    template <typename T>
    void registerSharedPtrType_Setter(const std::string& typeName) {
        static_assert(std::is_base_of_v<Reflection::IReflectable, T>, "T must derive from IReflectable");

        smartPtrSetterMap()[typeName] =
            [](void* fieldPtr, Reflection::IReflectable* instance) {
                auto* typed = static_cast<T*>(instance);
                if (!typed) {
                    *static_cast<std::shared_ptr<T>*>(fieldPtr) = nullptr;
                    return;
                }

                *static_cast<std::shared_ptr<T>*>(fieldPtr) =
                    std::shared_ptr<T>(typed);
            };
    }

    template <typename T>
    void registerWeakPtrType_Setter(const std::string& typeName) {
        static_assert(std::is_base_of_v<Reflection::IReflectable, T>, "T must derive from IReflectable");

        smartPtrSetterMap()[typeName] =
            [](void* fieldPtr, Reflection::IReflectable* instance) {
                auto* typed = static_cast<T*>(instance);
                if (!typed) {
                    *static_cast<std::weak_ptr<T>*>(fieldPtr) =
                        std::weak_ptr<T>{};
                    return;
                }

                *static_cast<std::weak_ptr<T>*>(fieldPtr) =
                    std::shared_ptr<T>(typed);
            };
    }

    template <typename T>
    void registerUniquePtrType_Setter(const std::string& typeName) {
        static_assert(std::is_base_of_v<Reflection::IReflectable, T>, "T must derive from IReflectable");

        smartPtrSetterMap()[typeName] =
            [](void* fieldPtr, Reflection::IReflectable* instance) {
                auto* typed = static_cast<T*>(instance);
                if (!typed) {
                    *static_cast<std::unique_ptr<T>*>(fieldPtr) = nullptr;
                    return;
                }

                *static_cast<std::unique_ptr<T>*>(fieldPtr) =
                    std::unique_ptr<T>(typed);
            };
    }

    // registerSharedPtrType_Loader,
    // registerWeakPtrType_Loader,
    // registerUniquePtrType_Loader are all in resources.hpp
    // because they need to use ResourceManager functions
    // and this file cannot include resources.hpp.

    // for containers like vector and unordered_map
    using ContainerSerialiser = std::function<void(const void* containerPtr, std::ostream& out, int indentLevel)>;

    using ContainerDeserialiser = std::function<void(Parser& p, void* containerPtr)>;

    std::unordered_map<std::string, ContainerSerialiser>& containerSerialiserMap();

    std::unordered_map<std::string, ContainerDeserialiser>& containerDeserialiserMap();


    // serialise fields to an out stream
    void serialiseFieldsToStream(const std::vector<std::pair<ReflectableField, void*>>& fields, std::ostream& out, int indentLv = 0);
    void serialiseField(std::string_view fieldName, const void* fieldPtr, std::ostream& out, int indentLv = 0);
    void deserialiseField(Parser& p, std::string_view typeName, void* ptr);
    void deserialiseObjBody(Parser& p, Reflection::IReflectable* obj);
    
    // register a vector type
    template <typename T>
    void registerVectorType_Serialiser(const std::string& fullTypeName,
                                       std::string_view elementTypeName) {

        // createa new lambda function for evaluating this container.
        containerSerialiserMap()[fullTypeName] =
            [elementTypeName](const void* ptr,
                              std::ostream& out,
                              int indentLevel) {
                const auto& container =
                    *static_cast<const std::vector<T>*>(ptr);

                out << "[";
                for (size_t i = 0; i < container.size(); ++i) {
                    if (i != 0) {
                        out << ", ";
                    }

                    serialiseField(elementTypeName,
                                   std::addressof(container[i]),
                                   out,
                                   indentLevel + 1);
                }
                out << "]";
            };
    }

    // register a map type 
    template <typename T>
    void registerMapType_Serialiser(const std::string& fullTypeName,
                                    std::string_view keyTypeName,
                                    std::string_view valTypeName) {
        containerSerialiserMap()[fullTypeName] =
            [keyTypeName, valTypeName](const void* ptr, std::ostream& out, int indentLevel) {
                const auto& container = *static_cast<const T*>(ptr);

                std::string innerIndent((indentLevel + 1) * 4, ' ');
                std::string outerIndent(indentLevel * 4, ' ');

                out << "{\n";
                for (const auto& [k, v] : container) {
                    serialiseField(keyTypeName, std::addressof(k), out, indentLevel + 1);
                    out << " : ";
                    serialiseField(valTypeName, std::addressof(v), out, indentLevel + 1);
                    out << "\n";
                }
                out << outerIndent << "}";
            };
    }

    template <typename T>
    void registerVectorType_Deserialiser(
        const std::string& fullTypeName,
        const std::string& elementTypeName)
    {
        containerDeserialiserMap()[fullTypeName] =
            [elementTypeName](Parser& p, void* ptr) {
                auto& values = *static_cast<std::vector<T>*>(ptr);
                values.clear();

                p.expectChar('[');

                while (!p.isChar(']') && !p.isEOF()) {
                    T value{};

                    deserialiseField(p, elementTypeName, &value);

                    values.push_back(std::move(value));
                    
                    while (p.isChar(',')) {
                        p.expectChar(',');
                    }
                }

                p.expectChar(']');
            };
    }

    template <typename T>
    void registerMapType_Deserialiser(const std::string& fullTypeName, const std::string& keyTypeName, const std::string& valTypeName) {
        using Key   = typename T::key_type;
        using Value = typename T::mapped_type;

        containerDeserialiserMap()[fullTypeName] = [keyTypeName, valTypeName](Parser& p, void* ptr) {
            
            auto& map = *static_cast<T*>(ptr);
            map.clear();

            p.expectChar('{');
            while (!p.isChar('}') && !p.isEOF()) {
                Key key{};

                deserialiseField(p, keyTypeName, &key);
                p.expectChar(':');
                
                Value val{};
                
                deserialiseField(p, valTypeName, &val);
                map[std::move(key)] = std::move(val);
            }
            p.expectChar('}');
        };
    }
}