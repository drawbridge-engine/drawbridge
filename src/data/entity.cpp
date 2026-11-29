#include <entity.hpp>
#include <algorithm>
#include <physics/physics.hpp>
#include <component/modeldraw.hpp>

using namespace Engine;

// create the entity ID pool
// responsible for allocating and deallocating IDs
IDPool<EntityID> Entity::s_entityPool = IDPool<EntityID>();

// where the entities that release() is called on are queued in.
std::queue<EntityID> Entity::s_releaseQueue = {};

std::shared_ptr<Entity> Entity::s_root = Entity::create("Root");

// create the entity list (use the id as the key)
// we DO want a shared_ptr here. if an entity somehow doesn't exist
// in this list, it will automatically be destroyed. this ensures
// if an entity exists, it is referenced in this unordered map.

std::unordered_map<EntityID, std::shared_ptr<Entity>>& Entity::getEntityMap() {
    static std::unordered_map<EntityID, std::shared_ptr<Entity>> map;
    return map;
}

// creat the entity!
std::shared_ptr<Entity> Entity::create(std::string name) {
    // actually create it
    // i have been experimenting with std::move because i haven't really used it yet
    if (auto newEntity = ResourceManager::newResource(new Entity())) {
        // creation succeeded, initialise
        newEntity->m_name = name;
        newEntity->_init();
        return newEntity;
    }
    return nullptr;
}

// was the transform dirty at any point this frame?
bool Entity::wasTransformDirty() {
    return m_transformDirty;
}

void Entity::_initQueuedComponents() {
    // while the queue has values in it
    while (m_componentInitQueue.size() != 0) {
        // get the front component
        auto component = m_componentInitQueue.front();
        // if the component pointer is invalid or init has run
        if (component.expired() || component.lock()->hasInitRun()) {
            // remove this element
            m_componentInitQueue.pop();
            continue;
        }
        component.lock()->initImpl();
    }
}

// basic initialisation
void Entity::_init() {
    // get a new entity ID from the pool
    m_id = s_entityPool.getNewID();
    log().logInfo("Creating new Entity with name {} and EntityID {}.", m_name, m_id);
    // add this entity to the entity list
    getEntityMap().emplace(m_id, shared_from_this());
    // parent this to the root node.
    setParent(s_root);
    // assign the transform entity reference
    transform.m_entity = this;
    if (this != s_root.get()) m_layer = LayerRegistry::get().getLayerViaName(layer_defaultLayer)->m_layerID;
}

Entity::~Entity() {
    log().logInfo("Entity {} with EntityID {} was destroyed.", m_name, m_id);
    release();
}

// remove this instance from the parent's children vector
void Entity::_removeSelfFromParentChildren() {
    if (!getParent()) return;

    // i love auto
    
    // get child vector
    auto& vector = getParent()->getChildren();
    auto _this = weak_from_this(); 
    // weak ptr does not have an operator== so std::find doesnt work because of course it doesn't
    auto it = std::find_if(vector.begin(), vector.end(), [&_this](const std::weak_ptr<Entity>& wp) {
        return !wp.owner_before(_this) && !_this.owner_before(wp);
    });

    // did we find the entity?
    if (it != vector.end()) {
        // yes, move it to the back and pop back.
        // we do it this way because the vector
        // might be quite big and we want to avoid
        // reordering a large vector when we don't need to
        *it = std::move(vector.back());
        vector.pop_back();
    }

}

EntityID Entity::getID() {
    return m_id;
}

void Entity::_releaseQueuedEntities() {
    // while the queue is not empty
    while (!s_releaseQueue.empty()) {
        // call release impl to actually release the entity
        getEntityViaID(s_releaseQueue.front())->_releaseImpl();
        // pop the front of the queue
        s_releaseQueue.pop();
    }
}

void Entity::release() {
    if (this->weak_from_this().expired() || m_released || m_queueReleased) {
        // if shared_ptr is expired, shared_from_this will throw an error
        // and complain so we have to be safe.
        return; 
    }
    if (this == s_root.get()) return; // don't delete the root entity 
    m_queueReleased = true;
    // push this to the release queue
    s_releaseQueue.push(m_id);
}

// untested
std::shared_ptr<Entity> Entity::duplicate(std::shared_ptr<Entity> newParent) {
    // create a new empty entity, with this name + (Copy)
    auto _ = create(this->m_name.append(" (Copy)"));

    // copy the transform
    _->transform = this->transform;
    // also change the entity ptr
    _->transform.m_entity = _.get();

    // if no new parent was specified, use the existing entities' parent
    if (!newParent) {
        if (!m_parent.expired()) _->setParent(m_parent.lock());
        else                     _->setParent(s_root);
    }
    else _->setParent(newParent);

    // set the entity stuff
    _->m_transformDirty           = this->m_transformDirty;
    _->m_enabledDirty             = this->m_enabledDirty;
    _->m_enabled                  = this->m_enabled;
    _->m_didPhysicsThisTick       = this->m_didPhysicsThisTick;
    _->m_interpolatePhysics       = this->m_interpolatePhysics;
    _->m_layer                    = this->m_layer;
    _->m_physicsGlobalMatrixCache = this->m_physicsGlobalMatrixCache;
    _->m_isRenderable             = this->m_isRenderable;

    // the component map is only a map of refs.
    // we need to copy all of them individually.
    for (const auto& pair : this->m_componentMap) {
        // duplicate the component
        // keep in mind the component duplicate function
        // will auto add itself to the entity component map. 
        pair.second->duplicate(_);
    }
    for (const auto& child : this->m_children) {
        // duplicate this entity's children and parent them to the new entity->
        // duplicate auto parents itself to the provided entity, remember.
        auto childPtr = child.lock();
        if (childPtr) childPtr->duplicate(_);
    }
    return _;
}

// release this shared_ptr. (remove all references of it.)
void Entity::_releaseImpl() {
    
    // keep a reference alive until end of scope
    auto _ = shared_from_this();

    // release all children
    // make a temporary copy of the children list.
    // this prevents the children removing themselves
    // from a list that is BEING iterated over.
    auto childrenToRelease = std::move(getChildren()); 
    for (auto& child : childrenToRelease) {

        // if child is not null (also get the child)
        // (really just a "just in case" check)
        if (auto sharedChild = child.lock()) {

            // delete the child too.
            // we don't need to remove it 
            // from the child list,
            // it will do that itself in it's
            // release function.
            sharedChild->_releaseImpl();
        }
    }

    // remove this entity from the parent's child list (see)
    _removeSelfFromParentChildren();

    // remove this entity from the entity list
    getEntityMap().erase(m_id);
    // release the entity id so it can be reused
    s_entityPool.releaseID(m_id);
    // released is now true. this is so the destructor doesn't call release again.
    m_released = true;
}

// get an entity via id.
Entity* Entity::getEntityViaID(EntityID id) {
    // get entity from map using id key
    auto iterator = getEntityMap().find(id);
    if (iterator != getEntityMap().end()) {
        return getEntityMap()[id].get(); // return raw ptr
    }
    // entity not found, return nullptr
    log().logError("Entity with ID {} doesn't exist!", id);
    return nullptr;
}

// get the parent
Entity* Entity::getParent() {
    // if parent is not null
    if (auto p = m_parent.lock()) {
        // return the parent raw pointer
        return p.get();
    }
    // parent not assigned, return nullptr
    return nullptr;
}

// get child by index
Entity* Entity::getChildAt(int index) {
    // if size is 1, 1st index is 0. 
    // to account, just add 1 to the index.
    if (getChildren().size() > index + 1) {
        // vector is big enough for this potential
        // object, so return the object at index.
        if (getChildren()[index].expired()) {
            log().logError("On Entity {} with ID {}, child at {} was null or dangling.", m_name, m_id, index);
        }
        return getChildren()[index].lock().get();
    }
    // index was bigger than the object.
    log().logError("On Entity {} with ID {}, Index of {} was outside the bounds of the child vector, which has a size of {}.", m_name, m_id, index, getChildren().size());
    return nullptr;
}

// get the number of children
size_t Entity::getChildCount() {
    return getChildren().size();
}

// get child by first reference of name. Potentially
// inefficient if the entity has a lot of children.
Entity* Entity::getChildByName(std::string name) {
    // loop through all children with a basic index loop
    for (const auto& child : getChildren()) {
        // skip over any expired children
        if (child.expired()) continue;
        // shared ref to child
        auto shared = child.lock();
        if (shared->m_name == name) return shared.get();
    }
    // no child was found.
    log().logError("On Entity {}, no child named {} was found.", m_id, name);
    return nullptr;
}

void Entity::setLayer(LayerID id,       bool cascade) {
    if (!LayerRegistry::get().getLayerViaID(id)) return; // return if the ID is not valid
    m_layer = id;

    // cascade down and register all children under this layer too.
    if (cascade) {
        for (const auto& e : getChildren()) {
            setLayer(id, true);
        }
    }
}
void Entity::setLayer(std::string name, bool cascade) {

    auto layer = LayerRegistry::get().getLayerViaName(name);
    if (!layer) return;

    m_layer = layer->m_layerID;

    // same thing, still setting these via id though.
    if (cascade) {
        for (const auto& e : getChildren()) {
            setLayer(m_layer, true);
        }
    }
}
void Entity::setLayer(Layer* layer,     bool cascade) {
    setLayer(layer->m_layerID, cascade);
}

// set this entity's parent
std::shared_ptr<Entity> Entity::setParent(std::shared_ptr<Entity> parent) {

    auto _this = shared_from_this();
    // if we are trying to set the parent to itself,
    // then uh dont do that
    if (parent == _this) return _this;

    // remove this entity from the parent's children vector 
    // (if this entity has a parent)
    _removeSelfFromParentChildren();

    // add this entity to the new parent's children vector
    parent->getChildren().push_back(weak_from_this());

    // m_parent is a weak_ptr, e is a raw ptr.
    // get the shared_ptr from the entity list.
    // getting the shared_ptr this way is 
    // actually the cheapest way of doing this.
    // (O(logN))
    // to clarify, you might think that 
    // m_parent = std::shared_ptr<Entity>(e) 
    // would be better, which is good thinking,
    // but it actually causes the parent to get
    // deleted at the end of scope.
    // it shouldn't, but for some reason it does.
    // idk why.
    m_parent = getEntityMap()[parent->m_id];
    _invalidateChildTransforms();

    return _this;
}

Entity* Entity::setParent(Entity* parent) {
    // if we are trying to set the parent to itself,
    // then uh dont do that
    if (parent == this) return this;

    // remove this entity from the parent's children vector 
    // (if this entity has a parent)
    _removeSelfFromParentChildren();

    // add this entity to the new parent's children vector
    parent->getChildren().push_back(weak_from_this());

    // m_parent is a weak_ptr, e is a raw ptr.
    // get the shared_ptr from the entity list.
    // getting the shared_ptr this way is 
    // actually the cheapest way of doing this.
    // (O(logN))
    // to clarify, you might think that 
    // m_parent = std::shared_ptr<Entity>(e) 
    // would be better, which is good thinking,
    // but it actually causes the parent to get
    // deleted at the end of scope.
    // it shouldn't, but for some reason it does.
    // idk why.
    m_parent = getEntityMap()[parent->m_id];
    _invalidateChildTransforms();

    return this;
}

std::shared_ptr<Entity> Entity::setParent(Entity& parent) {
    
    // set parent using ref instead
    std::shared_ptr ptr = std::shared_ptr<Entity>(&parent);
    setParent(ptr);
    return shared_from_this();
}

// add a child and return the pointer to that child
std::shared_ptr<Entity> Entity::addChild(std::shared_ptr<Entity> child) {
    return child->setParent(shared_from_this());
}

Entity& Entity::addChild(Entity& child) {
    
    // add child using ref instead
    std::shared_ptr ptr = std::shared_ptr<Entity>(&child);
    addChild(ptr);
    return child;
}


// call every update function on all components
void Entity::_updateComponents(double delta) {
    if (!m_enabled) return; // return early if entity is not enabled

    // loop through every component and call update.
    for (const auto& component : m_componentMap) {
        component.second->update(delta);
    }
    // update this entity's enabled state.
    // does nothing if the enabled state isnt queued to change.
    _updateEnabled();
}

// call every update function on all components
void Entity::_updatePhysicsComponents(double delta) {
    if (!m_enabled) return; // return early if entity is not enabled

    // loop through every component and call update.
    for (const auto& component : m_componentMap) {
        component.second->physicsUpdateImpl(delta);
    }
    // update this entity's enabled state.
    // does nothing if the enabled state isnt queued to change.
    _updateEnabled();
}

// call every lateUpdate function on all components
void Entity::_lateUpdateComponents(double delta) {
    if (!m_enabled) return;
    
    // loop through every component and call lateUpdate.
    for (const auto& component : m_componentMap) {
        component.second->lateUpdate(delta);
    }
    _updateEnabled();
}

void Entity::_pollComponentBehaviours(double delta) {
    // update all the components' update() functions. 
    for (const auto& e : Entity::getEntityMap()) {
        e.second->_updateComponents(delta);
    }
    // update all the lateupdate() functions.
    for (const auto& e : Entity::getEntityMap()) {
        e.second->_lateUpdateComponents(delta);
    }
    // update all the draw() functions.
    for (const auto& e : Entity::getEntityMap()) {
        e.second->_drawComponents();
    }
}

void Entity::_transformFlagReset() {
    // reset all the transformDirty flags.

    // stupidly i had this reset at the end of the above loop, 
    // but that could cause wasEntityTransformed()
    // to be false on every other frame in certain cases.

    // this drove me. up the fucking wall.
    // for FOUR hours.
    
    for (const auto& e : Entity::getEntityMap()) {
        if (e.second->m_queueTransformReset) {
            // set transformDirty to false, this is the end
            // of the frame as far as behaviour is aware.
            e.second->m_transformDirty = false; 
            e.second->m_queueTransformReset = false;
        }
    }
}

// get the real global matrix, taking physics into account
fm::mat4 Entity::getRealMatrix() {
    
    // the global matrix itself
    fm::mat4 global = transform.getGlobalMatrix();
    // if we didn't do physics this frame, return global as-is.
    if (!m_didPhysicsThisTick || !m_interpolatePhysics) return global;

    // we did physics this frame, so mix the matrices.
    // calculate the percentage of how long we've waited
    // for the next physics tick.
    float percent = (PhysicsImpl::physicsTick.count() / (1.0f / static_cast<float>(PhysicsImpl::tps)));
    // mix the pre physics update matrix with the current matrix.
    return m_physicsGlobalMatrixCache.mixed(global, percent);
};

void Entity::_pollPhysicsBehaviours(double delta) {
    // update all the components' physics() functions. 
    for (const auto& e : Entity::getEntityMap()) {
        // cache the matrix before we performed any physics calculations
        e.second->m_physicsGlobalMatrixCache = e.second->transform.getGlobalMatrix();
        // set this to false now, it only becomes true if we do anything.
        e.second->m_didPhysicsThisTick = false;
        e.second->_updatePhysicsComponents(delta);
    }
}

// call every draw function on all components
void Entity::_drawComponents() {
    if (!m_enabled) return;
    
    auto layer = LayerRegistry::get().getLayerViaID(m_layer);
    if (!layer || !layer->m_enabled) return; // if the layer is null for whatever reason

    // loop through every component and call drawImpl.
    // this sends the render commands to the renderer's
    // bucket array.
    for (const auto& component : m_componentMap) {
        auto _comp = component.second;
        // if th8is
        auto comp = _comp->canDraw() ? std::static_pointer_cast<ModelDraw>(_comp) : nullptr;
        if (comp) comp->drawImpl(layer);
    }
    _updateEnabled();
}

// return if this entity is enabled or not.
bool Entity::isEnabled() {
    return m_enabled;
}

// queue this entity to change it's enabled state at the end of the frame.
void Entity::setEnabled(bool enabled) {
    if (m_enabled != enabled) m_enabledDirty = true;
}

// force the entity to change it's enabled state immediately.
void Entity::forceSetEnabled(bool enabled) {
    m_enabled = enabled;
    if (m_enabled) _initQueuedComponents();
}

// update this entity's enabled state.
void Entity::_updateEnabled() {
    if (!m_enabledDirty) return; // no state change, return early.
    // state has been changed, apply the changes
    m_enabledDirty = false;
    m_enabled = !m_enabled;
    if (m_enabled) _initQueuedComponents();
}

// invalidate the transforms of every child
void Entity::_invalidateChildTransforms() {

    transform.m_globalDirty = true;
    // loop through every entity
    for (auto e : getEntityMap()) {
        e.second->transform.m_globalDirty = true;
    }
}