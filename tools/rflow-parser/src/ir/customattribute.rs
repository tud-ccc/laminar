use melior::{
    ir::{
        attribute::{Attribute, AttributeLike},
        operation::{OperationBuilder, OperationLike, OperationRef, OperationResult},
        r#type::{FunctionType, IntegerType, MemRefType, RankedTensorType},
        Type, TypeLike,
    },
    Context, Error, StringRef,
};
use mlir_sys::{mlirUnmanagedDenseResourceElementsAttrGet, MlirAttribute};
use std::os::raw::c_void;

pub(super) struct DenseResourceElementsAttribute<'c> {
    attribute: Attribute<'c>,
}

impl<'c> DenseResourceElementsAttribute<'c> {
    /// Creates a dense i32 array attribute.
    pub fn new(r#type: Type<'c>, name: &str, data: &[u8]) -> Self {
        unsafe {
            Self::from_raw(mlirUnmanagedDenseResourceElementsAttrGet(
                r#type.to_raw(),
                StringRef::new(name).to_raw(),
                data.as_ptr() as *mut c_void,
                data.len() as usize,
                1,
                false,
                None,
                std::ptr::null_mut(),
            ))
        }
    }
    unsafe fn from_raw(raw: MlirAttribute) -> Self {
        Self {
            attribute: unsafe { Attribute::from_raw(raw) },
        }
    }
    fn to_raw(&self) -> mlir_sys::MlirAttribute {
        self.attribute.to_raw()
    }
}
impl<'c> From<DenseResourceElementsAttribute<'c>> for Attribute<'c> {
    fn from(value: DenseResourceElementsAttribute<'c>) -> Self {
        unsafe { Self::from_raw(value.to_raw()) }
    }
}
