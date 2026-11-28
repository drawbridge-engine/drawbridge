#include <component/component.hpp>
#include <entity.hpp>
#include <component/camera.hpp>
#include <renderer.hpp>

using namespace Engine;

bool IComponent::hasInitRun() {
    return m_hasInit;
}

std::shared_ptr<IComponent> IComponent::duplicate(std::shared_ptr<Entity> newEntity) const {
    // actually duplicate the component
    auto c = m_duplicateFn(*this, newEntity);
    // allow addComponentInstance to set m_entity
    // by setting it to null first.
    c->m_entity = nullptr;
    // register the component with the entity
    newEntity->addComponentInstance(c);
    return c;
}

// get the entity this component is assigned to
Entity& IComponent::getEntity() {
    return *m_entity;
}

// get the entity this component is assigned to
const Entity& IComponent::getEntity() const {
    return *m_entity;
}

void IComponent::physicsUpdateImpl(double delta) {
    // do our physics update
    physicsUpdate(delta);
    if (entity.transform.isDirty()) {
        // we did do physics this frame.
        entity.m_didPhysicsThisTick = true;
    }
}