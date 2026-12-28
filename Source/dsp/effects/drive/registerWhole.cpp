// Pedals that stood here in pieces and are whole now: calls for register.cpp in one place.
namespace mr { class Registry; }
namespace mr::drive
{
void addPlumblineDrive (Registry&);
void addCathedralDistortion (Registry&);
void addEscarpmentDrive (Registry&);
void addReliquaryPreamp (Registry&);
void addObeliskPreamp (Registry&);              // ObeliskPreamp.cpp

void addWholePedals (Registry& r)
{
    addPlumblineDrive (r);
    addCathedralDistortion (r);
    addEscarpmentDrive (r);
    addReliquaryPreamp (r);
    addObeliskPreamp (r);
}
} // namespace mr::drive
