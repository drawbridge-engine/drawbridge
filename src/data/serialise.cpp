#include <serialise.hpp>
#include <fm/fmath.hpp>
#include <resources.hpp>
#include <gl_context.hpp>
#include <entity.hpp>

std::unordered_map<std::string, Engine::Serialise::SmartPtrExtractor>& Engine::Serialise::smartPtrPathExtMap() {
    static std::unordered_map<std::string, SmartPtrExtractor> map;
    return map;
}

std::unordered_map<std::string, Engine::Serialise::SmartPtrLoader>& Engine::Serialise::smartPtrLoaderMap() {
    static std::unordered_map<std::string, SmartPtrLoader> map;
    return map;
}

std::unordered_map<std::string, Engine::Serialise::SmartPtrSetter>& Engine::Serialise::smartPtrSetterMap() {
    static std::unordered_map<std::string, SmartPtrSetter> map;
    return map;
}

std::unordered_map<std::string, Engine::Serialise::ContainerSerialiser>& Engine::Serialise::containerSerialiserMap() {
    static std::unordered_map<std::string, ContainerSerialiser> map;
    return map;
}

std::unordered_map<std::string, Engine::Serialise::ContainerDeserialiser>& Engine::Serialise::containerDeserialiserMap() {
    static std::unordered_map<std::string, ContainerDeserialiser> map;
    return map;
}

// serialise reflected instance fields into an out stream
void Engine::Serialise::serialiseFieldsToStream(const std::vector<std::pair<ReflectableField, void*>>& fields, std::ostream& out, int indentLevel) {
    // loop through all the fields
    std::string indent(indentLevel * 4, ' ');

    for (const auto& [field, fieldPtr] : fields) {
        if (!fieldPtr) continue;

        out << indent << field.m_fieldName << " = ";
        serialiseField(field.m_fieldType, fieldPtr, out, indentLevel);
        out << "\n";
    }
}

void Engine::Serialise::serialiseField(std::string_view fieldType, const void* fieldPtr, std::ostream& out, int indentLevel) {

    #define SER(T, EXTRA) out << EXTRA << *static_cast<const T*>(fieldPtr) << EXTRA
    #define TRY_SERIALISE_STR(T) if (fieldType == #T) { SER(T, "\""); return; } 
    #define TRY_SERIALISE(T) if (fieldType == #T) { SER(T, ""); return; } 
    // primitive fields
    TRY_SERIALISE(float)
    TRY_SERIALISE(int)
    TRY_SERIALISE(unsigned int)
    TRY_SERIALISE(bool)
    TRY_SERIALISE(uint8_t)
    TRY_SERIALISE(uint16_t)
    TRY_SERIALISE(uint32_t)
    TRY_SERIALISE(uint64_t)
    TRY_SERIALISE(short)
    TRY_SERIALISE(double)
    TRY_SERIALISE(unsigned int)
    TRY_SERIALISE(unsigned short)
    TRY_SERIALISE(unsigned long)
    TRY_SERIALISE(unsigned long long)
    TRY_SERIALISE(long long)
    TRY_SERIALISE(long)
    TRY_SERIALISE(GLuint)
    TRY_SERIALISE(GLushort)
    TRY_SERIALISE(GLint)
    TRY_SERIALISE(GLshort)
    TRY_SERIALISE(GLbyte)
    TRY_SERIALISE(GLdouble)
    TRY_SERIALISE(GLbitfield)
    TRY_SERIALISE(bitfield)
    TRY_SERIALISE(EntityID)
    TRY_SERIALISE(LayerID)
    TRY_SERIALISE(fm::vec2)
    TRY_SERIALISE(fm::vec3)
    TRY_SERIALISE(fm::vec4)
    TRY_SERIALISE(fm::col)
    TRY_SERIALISE(fm::uvec2)
    TRY_SERIALISE(fm::uvec3)
    TRY_SERIALISE(fm::uvec4)
    TRY_SERIALISE(fm::ivec2)
    TRY_SERIALISE(fm::ivec3)
    TRY_SERIALISE(fm::ivec4)
    TRY_SERIALISE(fm::dvec2)
    TRY_SERIALISE(fm::dvec3)
    TRY_SERIALISE(fm::dvec4)
    TRY_SERIALISE_STR(std::string)
    TRY_SERIALISE_STR(std::string_view)
    TRY_SERIALISE_STR(char)
    TRY_SERIALISE_STR(unsigned char)
    TRY_SERIALISE_STR(std::filesystem::path);

    if (auto contIt = containerSerialiserMap().find(std::string(fieldType)); contIt != containerSerialiserMap().end()) {
        contIt->second(fieldPtr, out, indentLevel);
        return;
    }

    // resource pointers (std::shared_ptr<Texture2D>, for example)
    if (auto ptrIt = smartPtrPathExtMap().find(std::string(fieldType)); ptrIt != smartPtrPathExtMap().end() ) {
        IResource* res = ptrIt->second(fieldPtr);

        // is this an embedded resource?
        // (dynamic_cast should be fine here,
        // serialisation doesn't run very often)
        if (auto obj = dynamic_cast<IEmbeddedResource*>(res); !obj) {
            if (res) {
                std::string path = "";
                // does this path have a resource it can choose a name from?
                if (res->getResourcePath() == "") {
                    // nope, make up a path
                    path = proj_"autogen/_auto-";
                    path += std::string(res->getTypename()) + "-" + Time::timeStampForFile() + resource_defaultFileExt;
                }
                ResourceManager::saveResource(res, path);
                out << "\"" << res->getMetaResourcePath() << "\"";
            } else {
                out << "\"\"";
            }
        }
        else {
            // this IS an embedded resource, treat it as such
            out << "@type " << obj->getFullTypename() << " {\n";
            serialiseFieldsToStream(obj->getFields(), out, indentLevel);
            out << std::string(indentLevel * 4, ' ') << "}";
        }
        return;
    }
    // nested reflected structs/classes
    if (auto typeIt = Reflection::getTypeRegistry().find(fieldType); typeIt != Reflection::getTypeRegistry().end()) {
        out << "{\n";
        std::vector<std::pair<ReflectableField, void*>> nestedFields;
        for (const auto& sub : typeIt->second->getFields()) {
            nestedFields.emplace_back(
                sub,
                const_cast<char*>(static_cast<const char*>(fieldPtr)) + sub.m_fieldOffset
            );
        }
        serialiseFieldsToStream(nestedFields, out, indentLevel + 1);
        out << std::string(indentLevel * 4, ' ') << "}";
        return;
    }
}

void Engine::Serialise::deserialiseObjBody(Parser& p, Reflection::IReflectable* obj) {
    p.expectChar('{');

    std::unordered_map<std::string_view, std::pair<ReflectableField, void*>> fieldTable;

    for (const auto& [field, ptr] : obj->getFields()) {
        fieldTable[field.m_fieldName] = { field, ptr };
    }

    while (!p.isChar('}') && !p.isEOF()) {
        const size_t positionBefore = p.getPosition();

        std::string fieldName = p.getIdentifier();
        if (fieldName.empty()) {
            break;
        }

        p.expectChar('=');

        auto it = fieldTable.find(fieldName);

        if (it != fieldTable.end()) {
            const size_t before = p.getPosition();

            deserialiseField(p, it->second.first.m_fieldType, it->second.second);
            DBG.logInfo("Deserialised field '{}' as '{}'",
              fieldName,
              it != fieldTable.end()
                  ? it->second.first.m_fieldType
                  : "<unknown>");

            if (p.getPosition() == before) {
                p.skip();
            }
        } else {
            p.skip();
        }

        while (p.isChar(',')) {
            p.expectChar(',');
        }

        if (p.getPosition() <= positionBefore) {
            break;
        }
    }

    p.expectChar('}');
}

void Engine::Serialise::deserialiseField(Parser &p, std::string_view typeName, void *ptr) {

    #define DESER(T, FUN) *static_cast<T*>(ptr) = static_cast<T>(FUN)
    #define TRY_DESERIALISE(T, FUN) if (typeName == #T) DESER(T, FUN); else
    #define TRY_DESERIALISE_NUM(T) TRY_DESERIALISE(T, p.getNum())
    #define TRY_DESERIALISE_STR(T) TRY_DESERIALISE(T, p.getString()) 
    #define TRY_DESERIALISE_VEC(T, T2, COUNT) \
    if (typeName == #T) { \
        auto& v = *static_cast<T*>(ptr); \
        p.expectChar('('); \
        for (size_t i = 0; i < COUNT; ++i) { \
            v[i] = static_cast<T2>(p.getNum()); \
        } \
        p.skipToCloseVector(); \
    } else

    TRY_DESERIALISE_NUM(float)
    TRY_DESERIALISE_NUM(int)
    TRY_DESERIALISE_NUM(bool)
    TRY_DESERIALISE_NUM(uint8_t)
    TRY_DESERIALISE_NUM(uint16_t)
    TRY_DESERIALISE_NUM(uint32_t)
    TRY_DESERIALISE_NUM(uint64_t)
    TRY_DESERIALISE_NUM(short)
    TRY_DESERIALISE_NUM(double)
    TRY_DESERIALISE_NUM(unsigned int)
    TRY_DESERIALISE_NUM(unsigned short)
    TRY_DESERIALISE_NUM(unsigned long)
    TRY_DESERIALISE_NUM(unsigned long long)
    TRY_DESERIALISE_NUM(long long)
    TRY_DESERIALISE_NUM(long)
    TRY_DESERIALISE_NUM(GLuint)
    TRY_DESERIALISE_NUM(GLushort)
    TRY_DESERIALISE_NUM(GLint)
    TRY_DESERIALISE_NUM(GLshort)
    TRY_DESERIALISE_NUM(GLbyte)
    TRY_DESERIALISE_NUM(GLdouble)
    TRY_DESERIALISE_NUM(GLbitfield)
    TRY_DESERIALISE_NUM(bitfield)
    TRY_DESERIALISE_NUM(EntityID)
    TRY_DESERIALISE_NUM(LayerID)
    TRY_DESERIALISE_STR(std::string)
    TRY_DESERIALISE(char, p.getString()[0])
    TRY_DESERIALISE(unsigned char, p.getString()[0])
    TRY_DESERIALISE_STR(std::filesystem::path);
    TRY_DESERIALISE_VEC(fm::vec2, float, 2);
    TRY_DESERIALISE_VEC(fm::vec3, float, 3);
    TRY_DESERIALISE_VEC(fm::vec4, float, 4);
    TRY_DESERIALISE_VEC(fm::col,  float, 4);
    TRY_DESERIALISE_VEC(fm::uvec2, unsigned int, 2);
    TRY_DESERIALISE_VEC(fm::uvec3, unsigned int, 3);
    TRY_DESERIALISE_VEC(fm::uvec4, unsigned int, 4);
    TRY_DESERIALISE_VEC(fm::ivec2, int, 2);
    TRY_DESERIALISE_VEC(fm::ivec3, int, 3);
    TRY_DESERIALISE_VEC(fm::ivec4, int, 4);
    TRY_DESERIALISE_VEC(fm::dvec2, double, 2);
    TRY_DESERIALISE_VEC(fm::dvec3, double, 3);
    TRY_DESERIALISE_VEC(fm::dvec4, double, 4);

    if (auto contIt = containerDeserialiserMap().find(std::string(typeName)); contIt != containerDeserialiserMap().end()) {
        contIt->second(p, ptr);
    }
    else if (p.matchKeyword("@type")) {
        std::string parsedType = p.getIdentifier();

        auto regIt = Reflection::getTypeRegistry().find(parsedType);
        if (regIt != Reflection::getTypeRegistry().end() && regIt->second->createInstance) {
            
            auto instPtr = std::static_pointer_cast<Reflection::IReflectable>(regIt->second->createInstance());

            if (!instPtr) {
                DBG.logError("Failed to create nested '{}'", parsedType);
                return;
            }

            deserialiseObjBody(p, instPtr.get());

            if (auto res = std::dynamic_pointer_cast<IResource>(instPtr)) {
                res->onDeserialise();
            }

            if (auto setIt =smartPtrSetterMap().find(std::string(typeName)); setIt != smartPtrSetterMap().end()) {
                setIt->second(ptr, instPtr);
            } else {
                DBG.logError("No smart pointer setter registered for '{}'.", typeName);
            }
        }
    }
    else if (auto loadIt = smartPtrLoaderMap().find(std::string(typeName)); loadIt != smartPtrLoaderMap().end()) {
        std::string metaRcPath = p.getString();
        loadIt->second(ptr, metaRcPath);
    }
    else if (auto typeIt = Reflection::getTypeRegistry().find(typeName); typeIt != Reflection::getTypeRegistry().end()) {
        
        p.expectChar('{');
        std::unordered_map<std::string_view, std::pair<ReflectableField, void*>> subTable;

        for (const auto& subField : typeIt->second->getFields()) {
            subTable[subField.m_fieldName] = { subField, static_cast<char*>(ptr) + subField.m_fieldOffset };
        }

        while (!p.isChar('}') && !p.isEOF()) {
            std::string subName = p.getIdentifier();
            p.expectChar('=');

            if (auto subIt = subTable.find(subName);
                subIt != subTable.end()) {
                deserialiseField(p, subIt->second.first.m_fieldType, subIt->second.second);
            } else {
                p.skip();
            }

            while (p.isChar(',')) {
                p.expectChar(',');
            }
        }
        p.expectChar('}');
    }
}

void Engine::Serialise::Parser::skipWhitepsace() {
    // if the cursor pos isn't at the endd, and this char is a space or comma, skip it.
    while (m_pos < m_src.size() && (std::isspace(static_cast<unsigned char>(m_src[m_pos])) || m_src[m_pos] == ',')) {
        m_pos++;
    }
}

bool Engine::Serialise::Parser::isEOF() { 
    skipWhitepsace();
    return m_pos >= m_src.size();
}

bool Engine::Serialise::Parser::isChar(char c) {
    skipWhitepsace();
    return m_pos < m_src.size() && m_src[m_pos] == c;
}

bool Engine::Serialise::Parser::matchKeyword(std::string_view kw) {
    skipWhitepsace();

    size_t kwSz = kw.size();

    if (m_src.substr(m_pos, kwSz) == kw) {
        m_pos += kwSz;
        return true; 
    }
    return false;
}

void Engine::Serialise::Parser::expectChar(char c) {
    if (isChar(c)) m_pos++;
}

std::string Engine::Serialise::Parser::getIdentifier() {
    skipWhitepsace();

    size_t start = m_pos;

    while (m_pos < m_src.size() && !std::isspace(static_cast<unsigned char>(m_src[m_pos])) && !isCharIgnored(m_src[m_pos])) {
        m_pos++;
    }
    return m_src.substr(start, m_pos - start);
}

bool Engine::Serialise::Parser::isCharIgnored(char c) {
    for (size_t i = 0; i < parser_ignoredCharsLen; i++) {
        if (c == parser_ignoredChars[i]) return true;
    }
    return false;
}

std::string Engine::Serialise::Parser::getString() {
    skipWhitepsace();

    if (m_pos >= m_src.size() || m_src[m_pos] != '"') {
        return "";
    }

    ++m_pos;
    size_t start = m_pos;

    while (m_pos < m_src.size() && m_src[m_pos] != '"') {
        ++m_pos;
    }

    std::string result =
        std::string(m_src.data() + start, m_pos - start);

    if (m_pos < m_src.size() && m_src[m_pos] == '"') {
        ++m_pos;
    }

    return result;
}

double Engine::Serialise::Parser::getNum() {
    while (m_pos < m_src.size()) {
        char c = m_src[m_pos];

        if (std::isspace(static_cast<unsigned char>(c)) ||
            c == ',' ||
            c == '(' ||
            c == '[') {
            ++m_pos;
            continue;
        }

        break;
    }

    if (m_pos >= m_src.size()) {
        return 0.0;
    }

    char* end = nullptr;
    const char* begin =
        reinterpret_cast<const char*>(m_src.data()) + m_pos;

    double value = std::strtod(begin, &end);

    if (end != begin) {
        m_pos += static_cast<size_t>(end - begin);
    }

    return value;
}

void Engine::Serialise::Parser::skip() {
    skipWhitepsace();

    if (isChar('"')) {
        getString();
        return;
    }

    if (isChar('{') || isChar('[')) {
        char opening = m_src[m_pos];
        char closing = opening == '{' ? '}' : ']';

        int depth = 0;

        while (!isEOF()) {
            if (isChar(opening)) {
                ++m_pos;
                ++depth;
            } else if (isChar(closing)) {
                ++m_pos;
                --depth;
                if (depth == 0) {
                    return;
                }
            } else {
                ++m_pos;
            }
        }
        return;
    }

    getIdentifier();
}

void Engine::Serialise::Parser::skipToCloseVector() {
    while (m_pos < m_src.size() &&
           m_src[m_pos] != ')' &&
           m_src[m_pos] != ']') {
        ++m_pos;
    }

    if (m_pos < m_src.size()) {
        ++m_pos;
    }
}